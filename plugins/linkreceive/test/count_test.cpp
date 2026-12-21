// SPDX-License-Identifier: GPL-2.0-or-later
// What Playout counts: lost, out of order (played if in time, missed if not), sent twice, and left out by the sender.
#include "../Playout.h"
#include <cstdio>
#include <functional>
#include <random>
using namespace linkreceive;
static int bad = 0;
struct Sent { uint64_t count; double micros, arrived; int frames = 125; };
struct Counts { int lost, late, reordered, recovered, missed; double leftOutMs; };

/// 10 s of packets of 125 frames at 44.1 kHz, which take 5 to 8 ms; with `alt`, every other one is that long instead.
/// `change` may alter the list before it is played.
static void expect(const char *what, std::function<void(std::vector<Sent> &)> change, Counts want, double noiseUs = 20, double delayMs = 200, int alt = 0)
{
    const double length = 125e6 / 44100;
    std::mt19937 g(3); std::uniform_real_distribution<double> u(-noiseUs, noiseUs), way(5000, 8000);
    std::vector<Sent> list;
    double at = 0;
    for (uint64_t i = 0; at < 3528 * length; ++i) {
        const int f = alt && (i & 1) ? alt : 125;
        list.push_back({i + 1, at + u(g), at + way(g), f}); at += f * 1e6 / 44100;
    }
    change(list);
    auto p = std::make_unique<Playout>(); float l[128], r[128]; double now = -1e5;
    for (const Sent &s : list) {
        for (; now < s.arrived; now += 128e6 / 48000) p->render(l, r, 128, 48000, now, delayMs * 1e3, true);
        Packet *q = p->beginPush(); q->stream = 1; q->count = s.count; q->micros = s.micros; q->arrived = std::max(now, s.arrived); q->rate = 44100; q->frames = s.frames; q->samples.fill(8000); p->endPush();
    }
    for (int i = 0; i < 100; ++i, now += 128e6 / 48000) p->render(l, r, 128, 48000, now, delayMs * 1e3, true);
    const Counts got{int(p->stats.lost), int(p->stats.late), int(p->stats.reordered), int(p->stats.recovered), int(p->stats.missed), double(p->stats.leftOutMicros) / 1e3};
    const bool ok = got.lost == want.lost && got.late == want.late && got.reordered == want.reordered && got.recovered == want.recovered && got.missed == want.missed && std::fabs(got.leftOutMs - want.leftOutMs) < 0.5;
    printf("%s %-36s lost %d late %d reordered %d recovered %d missed %d left out %.1f ms\n", ok ? "ok  " : "FAIL", what, got.lost, got.late, got.reordered, got.recovered, got.missed, got.leftOutMs);
    bad += !ok;
}
static void hole(std::vector<Sent> &v, size_t at, double ms) { for (size_t i = at; i < v.size(); ++i) v[i].micros += ms * 1e3, v[i].arrived += ms * 1e3; }
// Only the session's time moves: the packets keep coming as before.
static void jump(std::vector<Sent> &v, size_t from, size_t to, double ms) { for (size_t i = from; i < std::min(to, v.size()); ++i) v[i].micros += ms * 1e3; }
// The network holds everything back, then delivers it at once.
static void stall(std::vector<Sent> &v, size_t at, double ms) { const double until = v[at].arrived + ms * 1e3; for (size_t i = at; i < v.size(); ++i) v[i].arrived = std::max(v[i].arrived, until); }

int main()
{
    const double ms = 125e3 / 44100;   // a packet
    expect("a clean stream", [](auto &) {}, {0, 0, 0, 0, 0, 0});
    expect("time stamps 3 ms off either way", [](auto &) {}, {0, 0, 0, 0, 0, 0}, 3000);
    expect("five packets lost in a row", [](auto &v) { v.erase(v.begin() + 1000, v.begin() + 1005); }, {5, 0, 0, 0, 5, 0});
    expect("a pair swapped", [](auto &v) { std::swap(v[1000], v[1001]); }, {1, 0, 1, 1, 0, 0});
    expect("a packet sent twice", [](auto &v) { v.insert(v.begin() + 1001, v[1000]); }, {0, 1, 0, 0, 0, 0});
    expect("a swapped one sent twice", [](auto &v) { std::swap(v[1000], v[1001]); v.insert(v.begin() + 1002, v[1001]); }, {1, 1, 1, 1, 0, 0});
    expect("a packet 40 places late, in time", [](auto &v) { const Sent s = v[1000]; v.erase(v.begin() + 1000); v.insert(v.begin() + 1040, s); }, {1, 0, 1, 1, 0, 0});
    expect("40 places late, Delay 60 ms", [](auto &v) { const Sent s = v[1000]; v.erase(v.begin() + 1000); v.insert(v.begin() + 1040, s); }, {1, 1, 1, 0, 1, 0}, 20, 60);
    expect("every 50th packet 3 places late", [](auto &v) { for (size_t i = 50; i + 3 < v.size(); i += 50) std::rotate(v.begin() + long(i), v.begin() + long(i) + 1, v.begin() + long(i) + 4); }, {70, 0, 70, 70, 0, 0});
    expect("sizes 125/31: a pair swapped", [](auto &v) { std::swap(v[1000], v[1001]); }, {1, 0, 1, 1, 0, 0}, 20, 200, 31);
    expect("sizes 125/31: three in reverse", [](auto &v) { std::swap(v[1000], v[1002]); }, {2, 0, 2, 2, 0, 0}, 20, 200, 31);
    expect("sizes 125/31: 40 places late", [](auto &v) { const Sent s = v[1001]; v.erase(v.begin() + 1001); v.insert(v.begin() + 1040, s); }, {1, 0, 1, 1, 0, 0}, 20, 200, 31);
    expect("sizes 125/31: one of two never comes", [](auto &v) { v.erase(v.begin() + 1001); std::swap(v[1000], v[1001]); }, {2, 0, 1, 1, 1, 0}, 20, 200, 31);
    expect("a packet 200 places late", [](auto &v) { const Sent s = v[1000]; v.erase(v.begin() + 1000); v.insert(v.begin() + 1200, s); }, {1, 1, 0, 0, 1, 0});
    expect("a hole of 60 ms", [](auto &v) { hole(v, 1000, 60); }, {0, 0, 0, 0, 0, 60});
    expect("ten holes of 13 ms", [](auto &v) { for (size_t i = 1; i <= 10; ++i) hole(v, 300 * i, 13); }, {0, 0, 0, 0, 0, 130});
    expect("ten holes of 100 ms", [](auto &v) { for (size_t i = 1; i <= 10; ++i) hole(v, 300 * i, 100); }, {0, 0, 0, 0, 0, 1000});
    expect("every other packet left out", [&](auto &v) { for (size_t i = 0; i < v.size(); ++i) { v[i].micros += double(i / 8) * 8 * ms * 1e3; v[i].arrived += double(i / 8) * 8 * ms * 1e3; } }, {0, 0, 0, 0, 0, 440 * 8 * ms});
    expect("lost and a hole are kept apart", [](auto &v) { hole(v, 2000, 60); v.erase(v.begin() + 1000, v.begin() + 1005); }, {5, 0, 0, 0, 5, 60});
    expect("the timeline moves back", [](auto &v) { jump(v, 1000, 9999, -80); }, {0, 0, 0, 0, 0, 0});
    // What a Maschine+ logged on 2026-12-20: the time went back by seconds, then forward again.
    expect("back 5.8 s for a second, then again", [](auto &v) { jump(v, 1000, 1350, -5875); jump(v, 1700, 2400, -9625); }, {0, 0, 0, 0, 0, 0});
    expect("back 1 s in two steps", [](auto &v) { jump(v, 1000, 1500, -500); jump(v, 1200, 1400, -500); }, {0, 0, 0, 0, 0, 0});
    expect("forward first, then back", [](auto &v) { jump(v, 1000, 1500, 3000); }, {0, 0, 0, 0, 0, 0});
    expect("forward for good", [](auto &v) { jump(v, 1000, 9999, 3000); }, {0, 0, 0, 0, 0, 0});
    expect("a hole after moving back for good", [](auto &v) { jump(v, 1000, 9999, -3000); hole(v, 2000, 60); }, {0, 0, 0, 0, 0, 60});
    expect("a hole after moving forward", [](auto &v) { jump(v, 1000, 9999, 3000); hole(v, 2000, 60); }, {0, 0, 0, 0, 0, 60});
    expect("a hole while the time is back", [](auto &v) { jump(v, 1000, 1800, -5000); hole(v, 1400, 60); }, {0, 0, 0, 0, 0, 60});
    expect("the network stalls for 300 ms", [](auto &v) { stall(v, 1000, 300); }, {0, 0, 0, 0, 0, 0});
    expect("a hole inside such a stall", [](auto &v) { hole(v, 1040, 60); stall(v, 1000, 300); }, {0, 0, 0, 0, 0, 60});
    puts(bad ? "count test FAILED" : "count test passed"); return bad;
}
