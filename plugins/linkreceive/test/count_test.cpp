// SPDX-License-Identifier: GPL-2.0-or-later
// What Playout counts: lost, out of order, sent twice, and left out by the sender.
#include "../Playout.h"
#include <cstdio>
#include <functional>
#include <random>
using namespace linkreceive;
static int bad = 0;
struct Sent { uint64_t count; double micros; };
struct Counts { int lost, late, reordered; double leftOutMs; };

/// 10 s of packets of 125 frames at 44.1 kHz. `change` may alter the list before it is played.
static void expect(const char *what, std::function<void(std::vector<Sent> &)> change, Counts want, double noiseUs = 20)
{
    const double length = 125e6 / 44100;
    std::mt19937 g(3); std::uniform_real_distribution<double> u(-noiseUs, noiseUs);
    std::vector<Sent> list;
    for (uint64_t i = 0; i < 3528; ++i) list.push_back({i + 1, double(i) * length + u(g)});
    change(list);
    auto p = std::make_unique<Playout>(); float l[128], r[128]; double now = -1e5;
    for (const Sent &s : list) {
        for (; now < s.micros; now += 128e6 / 48000) p->render(l, r, 128, 48000, now, 2e5, true);
        Packet *q = p->beginPush(); q->stream = 1; q->count = s.count; q->micros = s.micros; q->rate = 44100; q->frames = 125; q->samples.fill(8000); p->endPush();
    }
    for (int i = 0; i < 100; ++i, now += 128e6 / 48000) p->render(l, r, 128, 48000, now, 2e5, true);
    const Counts got{int(p->stats.lost), int(p->stats.late), int(p->stats.reordered), double(p->stats.leftOutMicros) / 1e3};
    const bool ok = got.lost == want.lost && got.late == want.late && got.reordered == want.reordered && std::fabs(got.leftOutMs - want.leftOutMs) < 0.5;
    printf("%s %-34s lost %d late %d reordered %d left out %.1f ms\n", ok ? "ok  " : "FAIL", what, got.lost, got.late, got.reordered, got.leftOutMs);
    bad += !ok;
}
static void hole(std::vector<Sent> &v, size_t at, double ms) { for (size_t i = at; i < v.size(); ++i) v[i].micros += ms * 1e3; }

int main()
{
    const double ms = 125e3 / 44100;   // a packet
    expect("a clean stream", [](auto &) {}, {0, 0, 0, 0});
    expect("time stamps 3 ms off either way", [](auto &) {}, {0, 0, 0, 0}, 3000);
    expect("five packets lost in a row", [](auto &v) { v.erase(v.begin() + 1000, v.begin() + 1005); }, {5, 0, 0, 0});
    expect("a pair swapped", [](auto &v) { std::swap(v[1000], v[1001]); }, {1, 1, 1, 0});
    expect("a packet sent twice", [](auto &v) { v.insert(v.begin() + 1001, v[1000]); }, {0, 1, 0, 0});
    expect("a swapped one sent twice", [](auto &v) { std::swap(v[1000], v[1001]); v.insert(v.begin() + 1002, v[1001]); }, {1, 2, 1, 0});
    expect("a packet 200 places late", [](auto &v) { const Sent s = v[1000]; v.erase(v.begin() + 1000); v.insert(v.begin() + 1200, s); }, {1, 1, 0, 0});
    expect("a hole of 60 ms", [](auto &v) { hole(v, 1000, 60); }, {0, 0, 0, 60});
    expect("ten holes of 13 ms", [](auto &v) { for (size_t i = 1; i <= 10; ++i) hole(v, 300 * i, 13); }, {0, 0, 0, 130});
    expect("ten holes of 100 ms", [](auto &v) { for (size_t i = 1; i <= 10; ++i) hole(v, 300 * i, 100); }, {0, 0, 0, 1000});
    expect("every other packet left out", [&](auto &v) { for (size_t i = 0; i < v.size(); ++i) v[i].micros += double(i / 8) * 8 * ms * 1e3; }, {0, 0, 0, 440 * 8 * ms});
    expect("lost and a hole are kept apart", [](auto &v) { hole(v, 2000, 60); v.erase(v.begin() + 1000, v.begin() + 1005); }, {5, 0, 0, 60});
    expect("the timeline moves back", [](auto &v) { hole(v, 1000, -80); }, {0, 0, 0, 0});
    puts(bad ? "count test FAILED" : "count test passed"); return bad;
}
