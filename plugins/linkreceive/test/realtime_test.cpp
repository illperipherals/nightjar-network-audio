// SPDX-License-Identifier: GPL-2.0-or-later
// Runs LinkReceiver in real time without an audio device or a plug-in host, and checks the result.
//   receive_test SECONDS OUT.wav [--delay ms] [--align 0|1|2] [--slot n] [--at "t:off,t:on,t:delay=ms,..."]
// Expects "link_audio_probe send --beat-clicks 1": clicks on the beats over a 440 Hz tone.
#include "../LinkReceiver.h"
#include <ableton/LinkAudio.hpp>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
using namespace std::chrono;
int main(int argc, char **argv)
{
    if (argc < 3) return 1;
    std::map<std::string, std::string> opt;
    for (int i = 3; i + 1 < argc; i += 2) opt[argv[i]] = argv[i + 1];
    const auto num = [&](const char *k, double d) { return opt.count(k) ? std::stod(opt[k]) : d; };
    double delay = num("--delay", 200);
    const auto align = static_cast<linkreceive::Align>(int(num("--align", 0)));
    std::vector<std::pair<double, std::string>> events;
    for (std::string s = opt["--at"]; !s.empty();) {
        const auto e = s.substr(0, s.find(',')); s = e.size() < s.size() ? s.substr(e.size() + 1) : "";
        events.push_back({std::stod(e), e.substr(e.find(':') + 1)});
    }
    ableton::LinkAudio link(120, "receive-test clock");
    link.enable(true);
    linkreceive::LinkReceiver rx;
    rx.setFormat(48000); rx.setHostTempo(120); rx.setSlot(int(num("--slot", 0))); rx.start(); rx.setEnabled(true);
    constexpr int N = 128;
    const int64_t total = int64_t(std::stod(argv[1]) * 48000) / N;
    const bool keep = std::string(argv[2]) != "-";   // "-": only the log, for long runs
    std::vector<float> out(size_t((keep ? total : 1) * N)), right(N);
    std::vector<double> phase;   // beats past a whole beat, for each click
    const auto t0 = link.clock().micros(); const auto s0 = steady_clock::now();
    size_t ev = 0; int64_t lastClick = -48000;
    for (int64_t k = 0; k < total; ++k) {
        std::this_thread::sleep_until(s0 + nanoseconds(k * N * 1000000000LL / 48000));
        while (ev < events.size() && events[ev].first <= double(k * N) / 48000) {
            const auto &c = events[ev++].second; fprintf(stderr, "event %s\n", c.c_str());
            if (c == "off") rx.setEnabled(false); else if (c == "on") rx.setEnabled(true);
            else if (c.rfind("delay=", 0) == 0) delay = std::stod(c.substr(6));
        }
        float *l = &out[keep ? size_t(k * N) : 0];
        rx.process(l, right.data(), N, delay / 1e3, align);
        for (int i = 0; i < N; ++i)
            if (l[i] > 0.6f && k * N + i - lastClick > 4800) {
                lastClick = k * N + i;
                const auto st = link.captureAppSessionState();
                const double unit = align == linkreceive::Align::Time ? delay * 1e3 : 0;   // whole beats vanish below
                const double b = st.beatAtTime(t0 + microseconds(llround((k * N + i) * 1e6 / 48000 - unit)), 4.);
                phase.push_back((b - std::round(b)) * 60000 / st.tempo());
                printf("click t=%.4f off_beat_ms=%.3f tempo=%.2f\n", double(lastClick) / 48000, phase.back(), st.tempo());
            }
    }
    printf("clicks %zu; slot 1 = \"%s\"\n", phase.size(), rx.slotText(1).c_str());
    rx.setEnabled(false); rx.stop();
    if (!keep) return 0;
    std::ofstream f(argv[2], std::ios::binary);
    const auto put = [&](uint32_t v, int n) { f.write(reinterpret_cast<const char *>(&v), n); };
    const auto bytes = uint32_t(out.size() * 4);
    f.write("RIFF", 4); put(36 + bytes, 4); f.write("WAVEfmt ", 8); put(16, 4); put(3, 2); put(1, 2);
    put(48000, 4); put(192000, 4); put(4, 2); put(32, 2); f.write("data", 4); put(bytes, 4);
    f.write(reinterpret_cast<const char *>(out.data()), bytes);
}
