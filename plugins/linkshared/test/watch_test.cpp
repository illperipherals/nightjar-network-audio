// SPDX-License-Identifier: GPL-2.0-or-later
#include "../Watch.h"
#include <cstdio>
#include <vector>
using namespace linkshared;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)
int main()
{
    SignalWatch w; std::vector<float> b(128), z(128);
    int changes = 0; Signal last = Signal::None;
    auto run = [&](float a, double s, float g = 1.f) {
        std::fill(b.begin(), b.end(), a); Signal r{};
        for (int i = 0; i < int(s * 375); ++i) { r = w.update(b.data(), z.data(), 128, g, 48000); changes += r != last; last = r; }
        return r; };
    CHECK(run(0, 1) == Signal::None);
    CHECK(run(0.01f, 0.01) == Signal::Low);          // up at once
    CHECK(run(0.3f, 0.01) == Signal::Good);
    CHECK(run(-1.0f, 0.01) == Signal::Clipping);     // negative peaks count
    CHECK(run(0, 1.5) == Signal::Clipping);          // held
    CHECK(run(0, 1) == Signal::None);
    CHECK(run(0.3f, 3, 0.f) == Signal::None);        // after the level
    run(0.0316f, 3); changes = 0;
    for (int i = 0; i < 20; ++i) run(i % 2 ? 0.033f : 0.030f, 2.5);
    CHECK(changes <= 1);                             // no flicker at a threshold
    changes = 0; for (int i = 0; i < 40; ++i) { run(0.5f, 0.1); run(0, 0.4); }
    CHECK(changes <= 1);                             // a beat does not flicker

    TempoWatch t;
    CHECK(!t.update(120, 100, true, 0)); CHECK(!t.update(120, 100, true, 0.9)); CHECK(t.update(120, 100, true, 1.1));
    CHECK(!t.update(120, 120.01, true, 1.2)); CHECK(!t.update(120, 100, true, 1.3)); CHECK(t.update(120, 100, true, 2.4));
    CHECK(!t.update(120, 100, false, 3)); CHECK(!t.update(0, 100, true, 9));

    DelayAdvisor d; double now = 100; int advice = 0;
    d.restart(now);
    auto feed = [&](double ms, double s) { for (int i = 0; i < int(s * 20); ++i) { now += 0.05; d.note(ms); advice = d.update(now, 5); } };
    feed(900, 1.9); CHECK(advice == 0);              // the bunch at the start does not count
    feed(60, 5); CHECK(advice == 0);
    feed(60, 4); CHECK(advice == 100);               // (60 + 5) * 1.1 + 20 = 91.5
    feed(200, 0.1); CHECK(advice == 250);            // up at once while little is known: 245.5
    feed(60, 70); CHECK(advice == 100);              // forgotten
    feed(66, 5); CHECK(advice == 100);               // 98.1
    feed(200, 0.1); CHECK(advice == 100);            // one bad second in a minute does not count
    feed(60, 10); feed(1800, 0.1); feed(60, 10); CHECK(advice == 100);   // nor do two
    for (int i = 0; i < 6; ++i) { feed(200, 0.1); feed(60, 5); }
    CHECK(advice == 250);                            // but a stall every five seconds does
    feed(60, 65); CHECK(advice == 100);
    // 35 s of audio up to 3 s late, as measured on 19 December 2026: no delay is meant to cover that
    int top = 0; for (int i = 0; i < 35; ++i) { feed(i % 3 ? 3000 : 900, 1); top = std::max(top, advice); }
    for (int i = 0; i < 70; ++i) { feed(60, 1); top = std::max(top, advice); }
    CHECK(top == 100); CHECK(advice == 100);
    feed(800, 70); CHECK(advice == 910);             // always that late: then it is what it takes (905.5)
    feed(9999, 70); CHECK(advice == 2000);
    d.restart(now); feed(-500, 12); CHECK(advice == 20);
    d.restart(now); for (int i = 0; i < 400; ++i) advice = d.update(now += 0.05, 5); CHECK(advice == 0);   // nothing came

    MinuteCount m; now = 50; auto count = [&](double s, uint64_t each) { int c = 0; for (int i = 0; i < int(s); ++i) c = m.update(now += 1, each); return c; };
    CHECK(count(5, 0) == 0); CHECK(count(1, 3) == 3); CHECK(count(40, 0) == 3);   // remembered
    CHECK(count(25, 0) == 0);                        // forgotten after a minute
    CHECK(count(300, 1) >= 50 && count(1, 1) <= 60); // a steady rate
    now += 10000; CHECK(m.update(now, 2) == 2);      // after a long pause
    CHECK(m.update(now, 5000000) == 1000000);

    puts(bad ? "watch test FAILED" : "watch test passed"); return bad;
}
