// SPDX-License-Identifier: GPL-2.0-or-later
// Prints every change of the receiver's status. Needs "link_audio_probe send" on the same network.
//   status_test SECONDS "t:off,t:on,t:delay=ms,t:second,..."
#include "../LinkReceiver.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
using namespace std::chrono;
int main(int, char **argv)
{
    const char *names[] = {"Off", "Searching", "Connecting", "Receiving", "Gaps", "In use", "Tempo differs"};
    std::vector<std::pair<double, std::string>> ev;
    for (std::string s = argv[2]; !s.empty();) {
        auto e = s.substr(0, s.find(',')); s = e.size() < s.size() ? s.substr(e.size() + 1) : "";
        ev.push_back({std::stod(e), e.substr(e.find(':') + 1)});
    }
    linkreceive::LinkReceiver a, b;
    for (auto *r : {&a, &b}) { r->setFormat(48000); r->setHostTempo(120); r->start(); }
    a.setEnabled(true);
    double delay = 0.2; int lastA = -1, lastB = -1; size_t next = 0; float l[128], r[128];
    const auto t0 = steady_clock::now(); const long n = long(std::stod(argv[1]) * 375);
    for (long i = 0; i < n; ++i) {
        std::this_thread::sleep_until(t0 + nanoseconds(i * 2666667));
        const double t = i / 375.0;
        while (next < ev.size() && t >= ev[next].first) {
            const auto &e = ev[next++].second; printf("%6.2f  > %s\n", t, e.c_str());
            if (e == "off") a.setEnabled(false); else if (e == "on") a.setEnabled(true);
            else if (e == "second") b.setEnabled(true); else if (e == "secondoff") b.setEnabled(false);
            else if (e.rfind("delay=", 0) == 0) delay = std::stod(e.substr(6)) / 1e3;
        }
        a.process(l, r, 128, delay, linkreceive::Align::Time); b.process(l, r, 128, delay, linkreceive::Align::Time);
        if (int s = int(a.status()); s != lastA) printf("%6.2f  %s\n", t, names[lastA = s]);
        if (int s = int(b.status()); s != lastB) printf("%6.2f  second: %s\n", t, names[lastB = s]);
        fflush(stdout);
    }
}
