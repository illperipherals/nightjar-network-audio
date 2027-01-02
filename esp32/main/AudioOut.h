// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

namespace nightjar {

/// Stereo out to an I2S DAC. The DAC's clock drives it: whenever a buffer has been played, `render`
/// fills it again, and is told when its first frame will be heard on this device's clock.
struct AudioOut
{
    static constexpr double kRate = 48000.0;
    static constexpr int kFrames = 128, kBuffers = 5;   // 2.7 ms each, 10.7 ms from render to DAC

    using Render = void (*)(float *left, float *right, int frames, double rate, double micros);
    static void start(Render render);

    static inline std::atomic<float> volume{1.0f};
    static inline std::atomic<uint32_t> underruns{0};     // blocks that came too late
    static inline std::atomic<uint32_t> worstMicros{0};   // for one block; 2667 is all there is
    static inline std::atomic<uint64_t> busyMicros{0}, blocks{0};
};

} // namespace nightjar
