// SPDX-License-Identifier: GPL-2.0-or-later
// Plays a Link Audio channel from the network on an I2S DAC. See ../README.md.
#include "AudioOut.h"
#include "Network.h"
#include "Receiver.h"

#include <driver/gpio.h>
#include <esp_console.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#if !CONFIG_SPIRAM
#error "The audio needs the external memory. Delete work/sdkconfig and build again"
#endif

using namespace nightjar;

namespace {

Receiver *gReceiver;
std::atomic<int64_t> gToneUntil{0};
std::atomic<bool> gWatch{false};
int gVolume = 100;

// ---- settings

struct Settings
{
    nvs_handle_t nvs = 0;
    Settings() { nvs_open("nightjar", NVS_READWRITE, &nvs); }
    ~Settings()
    {
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    std::string text(const char *key)
    {
        size_t size = 0;
        if (nvs_get_str(nvs, key, nullptr, &size) != ESP_OK || size < 2)
            return {};
        std::string value(size, 0);
        nvs_get_str(nvs, key, value.data(), &size);
        value.resize(size - 1);
        return value;
    }
};

void choose(const Channel &channel)
{
    gReceiver->choose(channel);
    Settings settings;
    nvs_set_str(settings.nvs, "peer", channel.peer.c_str());
    nvs_set_str(settings.nvs, "channel", channel.name.c_str());
}

void loadSettings()
{
    Settings settings;
    gReceiver->choose({settings.text("peer"), settings.text("channel")});
    int32_t value = 0;
    if (nvs_get_i32(settings.nvs, "delay", &value) == ESP_OK)
        gReceiver->setDelay(value);
    if (nvs_get_i32(settings.nvs, "volume", &value) == ESP_OK)
        gVolume = value;
}

void applyVolume()   // 1 is 60 dB down, 100 is full
{
    AudioOut::volume = gVolume == 0 ? 0.0f : std::pow(10.0f, 3.0f * (gVolume - 100) / 99.0f);
}

// ---- audio

void render(float *left, float *right, int frames, double rate, double micros)
{
    static float phase = 0.0f;
    gReceiver->render(left, right, frames, rate, micros);
    if (esp_timer_get_time() < gToneUntil) {
        for (int i = 0; i < frames; ++i) {
            left[i] = right[i] = 0.1f * std::sin(phase);
            phase += 2.0f * static_cast<float>(M_PI) * 440.0f / static_cast<float>(rate);
            if (phase > 2.0f * static_cast<float>(M_PI))
                phase -= 2.0f * static_cast<float>(M_PI);
        }
    }
}

// ---- console

void printReport()
{
    static uint64_t busy = 0, blocks = 0;
    const auto r = gReceiver->report();
    const uint64_t busyNow = AudioOut::busyMicros, blocksNow = AudioOut::blocks;
    const double load = blocksNow == blocks ? 0.0
                                            : 100.0 * static_cast<double>(busyNow - busy)
                                                  / (static_cast<double>(blocksNow - blocks) * 1e6 * AudioOut::kFrames / AudioOut::kRate);
    busy = busyNow;
    blocks = blocksNow;
    printf("peers %u, tempo %.2f, %lu Hz, buffer %.0f ms (lowest %.0f), clock %+.2f ms, delay %d ms (suggested %d)\n",
           static_cast<unsigned>(r.peers), r.tempo, static_cast<unsigned long>(r.rate), r.fillMs, r.minFillMs, r.errorMs,
           gReceiver->delay(), r.suggestedDelay);
    printf("packets %llu, lost %llu, missed %llu, gaps %llu, jumps %llu, refused %llu, overflow %llu\n", r.packets, r.lost,
           r.missed, r.gaps, r.seeks, r.rejected, r.overflow);
    printf("audio load %.0f%% (worst block %lu of 2667 us, %lu late), free memory %u + %u KB, Wi-Fi %d dBm\n", load,
           static_cast<unsigned long>(AudioOut::worstMicros.exchange(0)), static_cast<unsigned long>(AudioOut::underruns),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), Network::signal());
}

int wifiCommand(int argc, char **argv)
{
    if (argc < 2 || argc > 3 || !Network::setWifi(argv[1], argc == 3 ? argv[2] : "")) {
        printf("wifi \"name\" \"password\"\n");
        return 1;
    }
    printf("Saved. Connecting.\n");
    return 0;
}

int channelsCommand(int, char **)
{
    const auto list = gReceiver->channels();
    const auto playing = gReceiver->playing(), chosen = gReceiver->chosen();
    for (size_t i = 0; i < list.size(); ++i)
        printf("%s %2u  %s - %s\n", list[i] == playing ? ">" : " ", static_cast<unsigned>(i + 1), list[i].name.c_str(),
               list[i].peer.c_str());
    if (list.empty())
        printf("No channels yet.\n");
    if (!chosen.empty() && std::find(list.begin(), list.end(), chosen) == list.end())
        printf("Waiting for: %s - %s\n", chosen.name.c_str(), chosen.peer.c_str());
    return 0;
}

int playCommand(int argc, char **argv)
{
    const auto list = gReceiver->channels();
    const size_t number = argc == 2 ? strtoul(argv[1], nullptr, 10) : 0;
    if (argc == 2 && std::string(argv[1]) == "auto") {
        choose({});
    } else if (number >= 1 && number <= list.size()) {
        choose(list[number - 1]);
    } else {
        printf("play <number from \"channels\">, or play auto\n");
        return 1;
    }
    return 0;
}

int numberCommand(const char *key, int argc, char **argv, int low, int high)   // -1 if it isn't one
{
    char *end = nullptr;
    const long value = argc == 2 ? strtol(argv[1], &end, 10) : -1;
    if (argc != 2 || *end != 0 || end == argv[1] || value < low || value > high) {
        printf("%s <%d to %d>\n", key, low, high);
        return -1;
    }
    Settings settings;
    nvs_set_i32(settings.nvs, key, static_cast<int32_t>(value));
    return static_cast<int>(value);
}

int delayCommand(int argc, char **argv)
{
    const int value = numberCommand("delay", argc, argv, 20, 800);
    if (value >= 0)
        gReceiver->setDelay(value);
    return value < 0;
}

int volumeCommand(int argc, char **argv)
{
    const int value = numberCommand("volume", argc, argv, 0, 100);
    if (value >= 0) {
        gVolume = value;
        applyVolume();
    }
    return value < 0;
}

int statusCommand(int, char **)
{
    const auto address = Network::address();
    const auto playing = gReceiver->playing();
    static const char *const names[] = {"searching for channels", "connecting to", "playing"};
    if (!Network::hasWifi())
        printf("No Wi-Fi set. Type: wifi \"name\" \"password\"\n");
    else if (address.empty())
        printf("Wi-Fi: not connected\n");
    else
        printf("%s, %s %s\n", address.c_str(), names[static_cast<int>(gReceiver->state())],
               playing.empty() ? "" : (playing.name + " - " + playing.peer).c_str());
    printReport();
    return 0;
}

void startConsole()
{
    esp_console_repl_t *repl = nullptr;
    esp_console_repl_config_t config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    config.prompt = "nightjar>";
    config.task_stack_size = 8192;
    config.max_cmdline_length = 256;
#if CONFIG_NIGHTJAR_EMULATED
    const esp_console_dev_uart_config_t device = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&device, &config, &repl));
#else
    const esp_console_dev_usb_serial_jtag_config_t device = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&device, &config, &repl));
#endif
    const auto add = [](const char *name, const char *help, esp_console_cmd_func_t func) {
        esp_console_cmd_t command{};
        command.command = name;
        command.help = help;
        command.func = func;
        ESP_ERROR_CHECK(esp_console_cmd_register(&command));
    };
    add("wifi", "wifi \"name\" \"password\": connect to this network (2.4 GHz) from now on", wifiCommand);
    add("channels", "List the audio channels on the network", channelsCommand);
    add("play", "play 2: play the second channel of the list. play auto: whichever comes first", playCommand);
    add("delay", "delay 150: play this many ms after the sender, 20 to 800", delayCommand);
    add("volume", "volume 100: 0 to 100", volumeCommand);
    add("tone", "Play a test tone for 5 seconds, to check the DAC", [](int, char **) {
        gToneUntil = esp_timer_get_time() + 5000000;
        return 0;
    });
    add("status", "What it is doing, and how well", statusCommand);
    add("watch", "Print the status every 2 seconds. Again to stop", [](int, char **) {
        gWatch = !gWatch;
        return 0;
    });
    esp_console_register_help_command();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}

// ---- LED and button

void showState(int64_t ms)
{
    const bool on = Network::address().empty()                              ? ms % 250 < 125    // fast: no network
                    : gReceiver->state() == Receiver::State::Receiving      ? true
                                                                            : ms % 1000 < 100;  // short flashes: no audio
    gpio_set_level(static_cast<gpio_num_t>(CONFIG_NIGHTJAR_LED_GPIO), !on);
}

void readButton()   // every 50 ms
{
    static bool before = false;
    const bool pressed = gpio_get_level(static_cast<gpio_num_t>(CONFIG_NIGHTJAR_BUTTON_GPIO)) == 0;
    if (pressed && !before) {
        const auto list = gReceiver->channels();
        const auto at = std::find(list.begin(), list.end(), gReceiver->playing());
        if (!list.empty())
            choose(at == list.end() || at + 1 == list.end() ? list.front() : at[1]);
    }
    before = pressed;
}

} // namespace

extern "C" void app_main()
{
    esp_err_t error = nvs_flash_init();
    if (error == ESP_ERR_NVS_NO_FREE_PAGES || error == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        error = nvs_flash_init();
    }
    ESP_ERROR_CHECK(error);

    gpio_set_direction(static_cast<gpio_num_t>(CONFIG_NIGHTJAR_LED_GPIO), GPIO_MODE_OUTPUT);
    gpio_set_direction(static_cast<gpio_num_t>(CONFIG_NIGHTJAR_BUTTON_GPIO), GPIO_MODE_INPUT);
    gpio_pullup_en(static_cast<gpio_num_t>(CONFIG_NIGHTJAR_BUTTON_GPIO));

    const int64_t begin = esp_timer_get_time();
    gReceiver = new Receiver;
    ESP_LOGI("main", "receiver ready after %lld ms", (esp_timer_get_time() - begin) / 1000);
    loadSettings();
    applyVolume();
    AudioOut::start(render);
    Network::start();
    startConsole();

    uint32_t connections = 0;
    int64_t reported = 0;
#if CONFIG_NIGHTJAR_EMULATED
    gWatch = true;
#endif
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(50));
        const int64_t ms = esp_timer_get_time() / 1000;
        if (const uint32_t count = Network::connections; count != 0) {
            if (connections != 0 && count != connections)
                gReceiver->reconnect();
            connections = count;
            gReceiver->update();
        }
        readButton();
        showState(ms);
        if (gWatch && ms - reported >= 2000) {
            reported = ms;
            statusCommand(0, nullptr);
        }
    }
}
