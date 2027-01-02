// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioOut.h"

#include <esp_attr.h>
#include <esp_check.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include <algorithm>
#include <cmath>

#if CONFIG_NIGHTJAR_EMULATED
#include <lwip/sockets.h>
#else
#include <driver/i2s_std.h>
#endif

namespace nightjar {
namespace {

constexpr double kBlockMicros = 1e6 * AudioOut::kFrames / AudioOut::kRate;
AudioOut::Render gRender;

/// 32 bits a sample: the low ones carry what a 16-bit stream gains from the filter and the volume.
void renderBlock(int32_t *out, double micros)
{
    static float left[AudioOut::kFrames], right[AudioOut::kFrames];
    const int64_t begin = esp_timer_get_time();
    gRender(left, right, AudioOut::kFrames, AudioOut::kRate, micros);
    static float gain = 0.0f;
    const float step = (AudioOut::volume.load(std::memory_order_relaxed) - gain) / AudioOut::kFrames;
    for (int i = 0; i < AudioOut::kFrames; ++i) {
        gain += step;
        // The largest float below 2^31
        out[2 * i] = static_cast<int32_t>(std::clamp(left[i] * gain, -1.0f, 0.99999994f) * 2147483648.0f);
        out[2 * i + 1] = static_cast<int32_t>(std::clamp(right[i] * gain, -1.0f, 0.99999994f) * 2147483648.0f);
    }
    const auto spent = static_cast<uint32_t>(esp_timer_get_time() - begin);
    AudioOut::busyMicros.fetch_add(spent, std::memory_order_relaxed);
    AudioOut::blocks.fetch_add(1, std::memory_order_relaxed);
    if (spent > AudioOut::worstMicros.load(std::memory_order_relaxed))
        AudioOut::worstMicros.store(spent, std::memory_order_relaxed);
}

#if CONFIG_NIGHTJAR_EMULATED

/// QEMU's I2S makes no sound. Keeps the DAC's time and sends what it would get to the computer, port 5005.
void run(void *)
{
    static int32_t block[2 * AudioOut::kFrames];
    static int16_t wire[2 * AudioOut::kFrames];
    int sock = -1;
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(5005);
    to.sin_addr.s_addr = inet_addr("10.77.0.1");
    double next = static_cast<double>(esp_timer_get_time());
    for (;;) {
        const double now = static_cast<double>(esp_timer_get_time());
        if (now < next) {
            vTaskDelay(1);
            continue;
        }
        if (now - next > kBlockMicros * (AudioOut::kBuffers - 1)) {
            AudioOut::underruns.fetch_add(1);
            next = now;
        }
        renderBlock(block, next + kBlockMicros * (AudioOut::kBuffers - 1));
        next += kBlockMicros;
        for (int i = 0; i < 2 * AudioOut::kFrames; ++i)
            wire[i] = static_cast<int16_t>(block[i] >> 16);
        if (sock < 0)
            sock = socket(AF_INET, SOCK_DGRAM, 0);
        if (sock >= 0)
            sendto(sock, wire, sizeof wire, 0, reinterpret_cast<sockaddr *>(&to), sizeof to);
    }
}

#else

struct Played
{
    int32_t *buffer;
    int64_t micros;
};
QueueHandle_t gPlayed;

bool IRAM_ATTR onSent(i2s_chan_handle_t, i2s_event_data_t *event, void *)
{
    const Played played{static_cast<int32_t *>(event->dma_buf), esp_timer_get_time()};
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(gPlayed, &played, &woken);   // full only if render hangs: the buffer stays silent
    return woken == pdTRUE;
}

/// Sets up I2S itself, so that its interrupt runs on the same core. The driver silences a buffer after
/// onSent; on another core that could wipe out what was just rendered.
void run(void *)
{
    gPlayed = xQueueCreate(AudioOut::kBuffers, sizeof(Played));
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = AudioOut::kBuffers;
    channel.dma_frame_num = AudioOut::kFrames;
    channel.auto_clear_after_cb = true;   // silence, never old audio, if render is late
    i2s_chan_handle_t tx = nullptr;
    ESP_ERROR_CHECK(i2s_new_channel(&channel, &tx, nullptr));

    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(AudioOut::kRate));
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk = static_cast<gpio_num_t>(CONFIG_NIGHTJAR_BCK_GPIO);
    config.gpio_cfg.ws = static_cast<gpio_num_t>(CONFIG_NIGHTJAR_LCK_GPIO);
    config.gpio_cfg.dout = static_cast<gpio_num_t>(CONFIG_NIGHTJAR_DIN_GPIO);
    config.gpio_cfg.din = I2S_GPIO_UNUSED;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &config));

    i2s_event_callbacks_t callbacks{};
    callbacks.on_sent = onSent;
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx, &callbacks, nullptr));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));

    for (Played played; xQueueReceive(gPlayed, &played, portMAX_DELAY) == pdTRUE;) {
        // The other buffers play first, then this one again.
        const double heard = static_cast<double>(played.micros) + kBlockMicros * (AudioOut::kBuffers - 1);
        renderBlock(played.buffer, heard);
        if (static_cast<double>(esp_timer_get_time()) > heard)
            AudioOut::underruns.fetch_add(1, std::memory_order_relaxed);
    }
}

#endif

} // namespace

void AudioOut::start(Render render)
{
    gRender = render;
    xTaskCreatePinnedToCore(run, "audio", 8192, nullptr, configMAX_PRIORITIES - 3, nullptr, 1);
}

} // namespace nightjar
