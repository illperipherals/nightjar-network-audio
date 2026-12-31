// SPDX-License-Identifier: GPL-2.0-or-later
// Catch against a simulated session: what it loops, where, and that nothing clicks. Fails with a non-zero exit code.
#include "../Catch.h"
#include <cstdio>
#include <functional>
#include <memory>
using namespace linkreceive;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

/// Received audio whose samples follow from the beat they belong to, `delay` beats behind the session.
struct Rig {
    std::unique_ptr<Catch> c = std::make_unique<Catch>();
    double rate = 48000, tempo = 120, beat = 2.7, delay = 0.4, ppm = 0, jump = 0; int frames = 128, bars = 1; bool locked = true, silent = false;
    std::function<double(double)> tone; std::vector<float> out; std::vector<double> beats;   // what was heard, and when
    bool sounded = false;
    double per() const { return tempo / 60 / rate * (1 + ppm * 1e-6); }
    void block(std::vector<Catch::Event> ev = {})
    {
        std::vector<float> l(static_cast<size_t>(frames)), r(l);
        for (int i = 0; i < frames; ++i) { const double b = beat + i * per(); l[size_t(i)] = silent ? 0.f : float(tone(b - delay)); r[size_t(i)] = -l[size_t(i)]; beats.push_back(b); }
        sounded = c->process(l.data(), r.data(), frames, rate, {locked, beat, delay, tempo}, bars, !silent, ev.data(), int(ev.size()));
        for (int i = 0; i < frames; ++i) if (std::fabs(l[size_t(i)] + r[size_t(i)]) > 1e-3) { ++bad; puts("FAILED channels mixed up"); break; }
        out.insert(out.end(), l.begin(), l.end()); beat += frames * per();
    }
    void run(double seconds) { for (double t = 0; t < seconds; t += frames / rate) block(); }
    void clear() { out.clear(); beats.clear(); }
    double error(double shift, size_t from = 0) const   // rms against the tone `shift` beats later than the session
    { double s = 0; for (size_t i = from; i < out.size(); ++i) { const double e = out[i] - tone(beats[i] - shift); s += e * e; } return std::sqrt(s / double(out.size() - from)); }
    double step() const { double s = 0; for (size_t i = 1; i < out.size(); ++i) s = std::max(s, double(std::fabs(out[i] - out[i - 1]))); return s; }
};
// A bar that repeats: whole numbers of waves in each bar, so a loop of whole bars has no audible seam
static double bar(double b) { return .3 * std::sin(2 * M_PI * 220 * b / 4) + .1 * std::sin(2 * M_PI * 5 * b / 4); }
using K = Catch::Kind;

int main()
{
    for (const double delay : {0.4, 1.0, 4.0, 8.0, 3.9})
        for (const int at : {0, 77}) {   // the loop goes on the bar, whatever the delay and the moment
            Rig g; g.tone = bar; g.delay = delay; g.run(3.3); CHECK(g.error(delay) < 1e-4); CHECK(g.c->ready());
            g.clear(); g.block({{at, K::Toggle}}); CHECK(g.c->caught() && g.c->bars() == 1); g.run(9);
            const double e = g.error(0, 1000); CHECK(e < 2e-3); CHECK(g.step() < .02);
            printf("delay %.1f at %d: off by %.5f, largest step %.4f\n", delay, at, e, g.step());
            g.silent = true; g.clear(); g.run(5); CHECK(g.error(0) < 2e-3); CHECK(g.sounded);   // the network goes away
            g.locked = false; g.clear(); g.run(5); CHECK(g.error(0) < 2e-3);
            g.silent = false; g.locked = true; g.clear(); g.block({{at, K::Toggle}}); g.run(1); CHECK(!g.c->caught()); CHECK(g.error(delay, 1000) < 1e-4); CHECK(g.step() < .02);
        }
    {   // longer loops, the seam, and the copy out of the ring while it goes round many times
        for (const int bars : {2, 4, 8}) {
            Rig g; g.tone = [bars](double b) { return .3 * std::sin(2 * M_PI * (220 * bars + 1) * b / (4 * bars)); }; g.bars = bars; g.run(24); g.clear();
            g.block({{5, K::Take}}); CHECK(g.c->bars() == bars); g.run(50); CHECK(g.error(0, 1000) < 2e-3); CHECK(g.step() < .02);
        }
    }
    {   // as much as there is: half, a quarter; nothing under a bar
        Rig g; g.tone = bar; g.bars = 8; g.run(1.9); CHECK(!g.c->ready()); g.block({{0, K::Take}}); CHECK(!g.c->caught());
        g.run(3); g.block({{0, K::Take}}); CHECK(g.c->bars() == 2);
        Rig s; s.tone = bar; s.bars = 8; s.tempo = 60; s.run(30); s.block({{0, K::Take}}); CHECK(s.c->bars() == 4);   // 8 bars of 60 BPM are 32 s
        Rig n; n.tone = bar; n.silent = true; n.run(5); CHECK(n.c->seconds() == 0 && !n.sounded); n.block({{0, K::Take}}); CHECK(!n.c->caught());
    }
    {   // it keeps to a session whose clock differs from the audio's, follows a jump and a new tempo
        Rig g; g.tone = bar; g.run(3); g.block({{0, K::Take}}); g.ppm = 200; g.run(3); g.clear(); g.run(60); const double e = g.error(0); CHECK(e < .03);
        printf("clock 200 ppm off: %.4f\n", e); g.beat += 1.3; g.run(1.5); g.clear(); g.run(5); CHECK(g.error(0) < .03); CHECK(g.step() < .02);
        g.ppm = 0; g.tempo = 126; g.run(3); g.clear(); g.run(20); CHECK(g.error(0) < .02); CHECK(g.step() < .02);
        g.rate = 48000; g.tempo = 90; g.run(3); g.clear(); g.run(20); CHECK(g.error(0) < .02);
    }
    {   // slices: hits on every sixteenth, each of its own height; slice 1 is the first bar line
        Rig g; g.tone = [](double b) { const double s = b * 4, k = std::floor(s); const int n = int(k - 16 * std::floor(k / 16)); return s - k < .02 ? .1 + .05 * n : 0.; };
        g.run(3.1); g.block({{0, K::Take}}); g.run(.5);
        for (int k = 0; k < 16; ++k) {
            g.clear(); g.block({{31, K::Slice, k, 60 + k}}); CHECK(g.c->slice() == k);
            size_t first = 0; const double want = .1 + .05 * k; while (first < g.out.size() && std::fabs(g.out[first] - want) > .02) ++first;
            if (first > 31 + 48 + 60) { printf("slice %d: hit at %zu\n", k, first); CHECK(false); }
            g.run(.05); g.block({{0, K::Lift, 0, 99}}); CHECK(g.c->slice() == k); g.block({{0, K::Lift, 0, 60 + k}}); CHECK(g.c->slice() == -1);
            g.run(.01); g.clear(); g.run(.3); CHECK(g.error(0) < .03);   // back where the loop would be
        }
        g.clear(); g.block({{3, K::Slice, 2, 1}, {3, K::Slice, 3, 2}, {40, K::Slice, 4, 3}, {41, K::Lift, 0, 1}, {41, K::Lift, 0, 3}, {50, K::Release}, {60, K::Take}}); g.run(1);
    }
    {   // a pad with nothing caught catches, and many quick presses do no harm
        Rig g; g.tone = bar; g.run(3); g.block({{9, K::Slice, 5, 65}}); CHECK(g.c->caught() && g.c->slice() == -1);
        unsigned s = 1; const auto dice = [&](int n) { s = s * 1103515245u + 12345u; return int(s >> 16) % n; };
        for (int i = 0; i < 40000; ++i) { g.frames = 1 + dice(1024); g.bars = 1 << dice(4); g.block({{dice(g.frames), K(dice(6)), dice(16), dice(4)}}); }
        for (float x : g.out) if (!(std::fabs(x) < .9f)) { CHECK(false); break; }
        g.frames = 128; g.bars = 1; g.block({{0, K::Release}}); g.run(.1); g.block({{0, K::Take}}); g.run(1); g.clear(); g.run(5); CHECK(g.error(0) < 2e-3);
        g.c->reset(); CHECK(!g.c->caught() && !g.c->ready());
    }
    for (const double delay : {0.4, 1.0, 3.9}) for (const int bars : {1, 4}) {   // a loop for another thread: from a bar line on, and round without a click
        Rig g; g.tone = [bars](double b) { return .3 * std::sin(2 * M_PI * (220 * bars + 1) * b / (4 * bars)); }; g.delay = delay; g.bars = bars; g.run(9.3);
        g.block({{3, K::Keep}}); CHECK(!g.c->keeping() && !g.c->lent()); g.block({{40, K::Take}}); g.run(.5); CHECK(!g.c->lent());
        g.block({{0, K::Keep}}); const int number = g.c->keeping(); CHECK(number > 0); g.run(.01); const auto *lent = g.c->lent(); CHECK(lent); if (!lent) continue;
        CHECK(lent->bars == bars && lent->tempo == 120 && lent->rate == 48000 && lent->length == bars * 96000 && lent->number == number);
        const auto at = [&](int64_t i) { return lent->samples[2 * ((lent->first + i) % lent->length)] / 32767.; };
        // A whole number of bars late in the session is where this frame was heard: the tone goes round once in the loop, so its place shows
        double best = 1; for (int k = 0; k < bars; ++k) { double worst = 0; for (int64_t i = 0; i < lent->length; i += 97) worst = std::max(worst, std::fabs(at(i) - g.tone(4 * k + i / 24000.))); best = std::min(best, worst); }
        printf("kept, delay %.1f, %d bars: off by %.5f\n", delay, bars, best); CHECK(best < 3e-3);
        const std::vector<int16_t> was(lent->samples, lent->samples + 2 * lent->length);   // newer loops leave it alone
        g.block({{0, K::Take}}); CHECK(g.c->keeping() == 0); g.run(.1); g.block({{0, K::Keep}}); CHECK(g.c->keeping() == number + 1); g.clear(); g.run(.1);
        CHECK(g.c->lent()->number == number && std::equal(was.begin(), was.end(), lent->samples)); CHECK(g.step() < .02);
        g.c->giveBack(); g.run(.2); CHECK(g.c->lent() && g.c->lent()->number == number + 1); g.c->giveBack();
        g.run(.1); CHECK(!g.c->lent()); g.block({{0, K::Release}}); CHECK(g.c->keeping() == 0);
        g.block({{0, K::Take}}); g.block({{0, K::Keep}, {9, K::Release}}); g.run(1); CHECK(!g.c->lent());   // let go before it was copied
    }
    puts(bad ? "catch test FAILED" : "catch test passed"); return bad != 0;
}
