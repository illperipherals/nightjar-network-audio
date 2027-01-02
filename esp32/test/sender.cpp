// SPDX-License-Identifier: GPL-2.0-or-later
// A Link Audio sender for the test of the ESP32-S3 receiver: two channels, a sine each.
// sender <seconds> <sample rate>
#include <ableton/LinkAudio.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

int main(int argc, char **argv)
{
    using namespace std::chrono;
    const int seconds = argc > 1 ? atoi(argv[1]) : 60;
    const auto rate = static_cast<uint32_t>(argc > 2 ? atoi(argv[2]) : 48000);
    constexpr size_t kFrames = 256;
    ableton::LinkAudio link(120.0, "Test sender");
    link.enable(true);
    link.enableLinkAudio(true);
    ableton::LinkAudioSink one(link, "One", 2 * kFrames), two(link, "Two", 2 * kFrames);
    const auto begin = link.clock().micros();
    uint64_t frame = 0;
    int sent = 0;
    while (link.clock().micros() - begin < std::chrono::seconds(seconds)) {
        const auto due = begin + microseconds(frame * 1000000 / rate);
        std::this_thread::sleep_for(due - link.clock().micros());
        const auto state = link.captureAudioSessionState();
        int channel = 0;
        for (auto *sink : {&one, &two}) {
            const double left = channel == 0 ? 1000.0 : 600.0, right = channel == 0 ? 1500.0 : 900.0;
            ++channel;
            ableton::LinkAudioSink::BufferHandle b(*sink);
            if (!b)
                continue;
            for (size_t i = 0; i < kFrames; ++i) {
                const double t = static_cast<double>(frame + i) / rate;
                b.samples[2 * i] = static_cast<int16_t>(std::lround(16384 * std::sin(2 * M_PI * left * t)));
                b.samples[2 * i + 1] = static_cast<int16_t>(std::lround(8192 * std::sin(2 * M_PI * right * t)));
            }
            sent += b.commit(state, state.beatAtTime(due, 4.0), 4.0, kFrames, 2, rate);
        }
        frame += kFrames;
    }
    printf("sent %d buffers, peers %zu\n", sent, link.numPeers());
}
