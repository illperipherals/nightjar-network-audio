// SPDX-License-Identifier: GPL-2.0-or-later
// Simulated sender, network and audio clock around Playout. Fails with a non-zero exit code.
#include "../Playout.h"
#include <cstdio>
#include <functional>
#include <algorithm>
#include <random>
using namespace linkreceive;

struct Case {
    const char *name; double srcRate = 48000, outRate = 48000, ppm = 0, freq = 440;
    int srcBlock = 68, outBlock = 128; double jitterMs = 5, burstMs = 0, loss = 0, stampNoiseUs = 20;
    double delayMs = 200, seconds = 20;
    bool unordered = false; double twice = 0;
    int altBlock = 0; bool randomBlock = false;  // packet sizes: every other one this long, or any from 16 to 640 frames
     // each packet delayed on its own, so they overtake each other; share sent twice
    double outageAt = -1, outageLen = 0;      // network
    double pauseAt = -1, pauseLen = 0;        // sender's audio stops, counts stay consecutive
    double shiftAt = -1, shiftMs = 0;         // timeline moves
    double newDelayAt = -1, newDelayMs = 0, newStreamAt = -1, stopAt = -1;
    int maxDropouts = 0, minDropouts = 0, maxSeeks = 0, minSeeks = 0;
    double maxTimingUs = 60, maxErrDb = -60;
};

static bool run(const Case &c)
{
    auto p = std::make_unique<Playout>();
    std::mt19937 g(7);
    std::uniform_real_distribution<double> u(0, 1);
    struct Sent { double arrive; Packet p; };
    std::vector<Sent> net;
    const double amp = 0.5, trueRate = c.srcRate * (1 + c.ppm * 1e-6);
    double lastArrive = 0; uint64_t count = 1; uint32_t stream = 1;
    for (int64_t s = 0, blk = c.srcBlock; s / trueRate < c.seconds; s += blk) {
        blk = c.randomBlock ? 16 + int(u(g) * 625) : c.altBlock && (count & 1) ? c.altBlock : c.srcBlock;
        const double t = s / trueRate;
        if (c.pauseAt >= 0 && t >= c.pauseAt && t < c.pauseAt + c.pauseLen) continue;
        if (c.stopAt >= 0 && t >= c.stopAt) break;
        Sent q; q.p.count = count++;
        if (c.newStreamAt >= 0 && t >= c.newStreamAt && stream == 1) { stream = 2; count = 2; q.p.count = 1; }
        q.p.stream = stream; q.p.rate = uint32_t(c.srcRate); q.p.frames = int(blk);
        const double shift = c.shiftAt >= 0 && t >= c.shiftAt ? c.shiftMs * 1e3 : 0;
        q.p.micros = 1e6 + t * 1e6 + shift + (u(g) - .5) * 2 * c.stampNoiseUs;
        for (int i = 0; i < blk; ++i) {
            const double x = amp * std::sin(2 * M_PI * c.freq * ((s + i) / trueRate));
            q.p.samples[2 * i] = int16_t(std::lround(32767 * x)); q.p.samples[2 * i + 1] = int16_t(std::lround(-32767 * x));
        }
        const bool out = c.outageAt >= 0 && t >= c.outageAt && t < c.outageAt + c.outageLen;
        if (out || u(g) < c.loss) continue;
        double a = t + double(blk) / trueRate + u(g) * c.jitterMs / 1e3;
        if (c.burstMs > 0) a = std::ceil(a / (c.burstMs / 1e3)) * c.burstMs / 1e3;
        lastArrive = std::max(lastArrive, a); q.arrive = c.unordered ? a : lastArrive; net.push_back(q);
        if (u(g) < c.twice) { q.arrive += 1e-3 + u(g) * c.jitterMs / 1e3; net.push_back(q); }
    }
    std::stable_sort(net.begin(), net.end(), [](const Sent &x, const Sent &y) { return x.arrive < y.arrive; });
    uint64_t inversions = 0; for (size_t i = 1; i < net.size(); ++i) inversions += net[i].p.stream == net[i - 1].p.stream && net[i].p.count < net[i - 1].p.count;
    std::vector<float> L, R(size_t(c.outBlock)), l(size_t(c.outBlock)); size_t n = 0; uint64_t over = 0;
    for (int64_t k = 0; k / c.outRate < c.seconds; k += c.outBlock) {
        const double t = k / c.outRate;
        while (n < net.size() && net[n].arrive <= t) { if (auto *s = p->beginPush()) { *s = net[n].p; p->endPush(); } else ++over; ++n; }
        const double d = c.newDelayAt >= 0 && t >= c.newDelayAt ? c.newDelayMs : c.delayMs;
        p->render(l.data(), R.data(), c.outBlock, c.outRate, 1e6 + t * 1e6, d * 1e3, true);
        for (int i = 0; i < c.outBlock; ++i) if (std::fabs(l[i] + R[i]) > 2e-4) { printf("FAIL %s: channels mixed up\n", c.name); return false; }
        L.insert(L.end(), l.begin(), l.end());
    }
    // Two first-order averages of a second each trail a drifting clock by 2 us per ppm.
    // Fit the tone in the last 4 s in pieces of 50 ms: amplitude, timing and what is left over
    const double d = (c.newDelayAt >= 0 ? c.newDelayMs : c.delayMs) / 1e3 + (c.shiftAt >= 0 ? c.shiftMs / 1e3 : 0);
    const size_t len = size_t(c.outRate * .05); double worstT = 0, worstE = -200, minA = 9, maxA = 0;
    const bool silentEnd = c.stopAt >= 0;
    if (c.loss == 0 && !silentEnd)
        for (size_t b = size_t((c.seconds - 4) * c.outRate); b + len < L.size(); b += len) {
            double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0, yy = 0;
            for (size_t i = b; i < b + len; ++i) {
                const double w = 2 * M_PI * c.freq * (i / c.outRate - d), s = std::sin(w), q = std::cos(w);
                ss += s * s; sc += s * q; cc += q * q; ys += L[i] * s; yc += L[i] * q; yy += double(L[i]) * L[i];
            }
            const double det = ss * cc - sc * sc, A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
            const double a = std::hypot(A, B), res = std::max(yy - A * ys - B * yc, 1e-18) / double(len);
            worstT = std::max(worstT, std::fabs(std::atan2(B, A) / (2 * M_PI * c.freq)) * 1e6);
            worstE = std::max(worstE, 10 * std::log10(res / (amp * amp / 2))); minA = std::min(minA, a); maxA = std::max(maxA, a);
        }
    // A click is a step the tone and a 1 ms fade cannot make
    double step = 0; for (size_t i = 1; i < L.size(); ++i) step = std::max(step, double(std::fabs(L[i] - L[i - 1])));
    const double allowed = amp * (2 * M_PI * c.freq / c.outRate * 1.02 + c.srcRate / c.outRate / 45) + 1e-3;
    double tail = 0; if (silentEnd) for (size_t i = L.size() - size_t(c.outRate); i < L.size(); ++i) tail = std::max(tail, double(std::fabs(L[i])));
    const auto drop = int(p->stats.dropouts), seeks = int(p->stats.seeks);
    const bool ok = worstT <= c.maxTimingUs && worstE <= c.maxErrDb && drop <= c.maxDropouts && drop >= c.minDropouts && seeks <= c.maxSeeks
        && seeks >= c.minSeeks && (c.freq > 5000 || step <= allowed) && tail == 0 && over == 0
        && (c.loss > 0 || silentEnd || c.maxErrDb > 0 || (minA > amp * .985 && maxA < amp * 1.015));
    printf("%s %-26s timing %6.1f us  residual %7.1f dB  level %.3f-%.3f  step %.4f/%.4f  dropouts %d seeks %d lost %d late %d reordered %d recovered %d missed %d overtaken %llu minfill %.1f ms\n",
           ok ? "ok  " : "FAIL", c.name, worstT, worstE, minA / amp, maxA / amp, step, allowed, drop, seeks, int(p->stats.lost), int(p->stats.late), int(p->stats.reordered), int(p->stats.recovered), int(p->stats.missed), (unsigned long long)inversions, double(p->stats.minFillMs));
    return ok;
}

/// Pushes a steady tone level from `t` on for `seconds`, and renders alongside it. Returns the loudest output.
static float play(Playout &p, uint64_t &count, double &t, double seconds, bool send)
{
    float l[128], r[128], top = 0;
    for (double end = t + seconds; t < end; t += 128 / 48000.) {
        if (send)
            if (auto *q = p.beginPush()) { q->stream = 1; q->count = count++; q->rate = 48000; q->frames = 128; q->arrived = t * 1e6; q->micros = t * 1e6; q->samples.fill(8000); p.endPush(); }
        p.render(l, r, 128, 48000, t * 1e6, 100e3, true);
        for (float x : l) top = std::max(top, std::fabs(x));
    }
    return top;
}

/// The tags of the ring come round after 2^32 frames. Audio from before must not play again then.
static bool oldAudio()
{
    const double day = 4294967296. / 48000; bool ok = true;
    for (const bool returns : {false, true}) {   // the sender stays away, or goes on in the same stream
        auto p = std::make_unique<Playout>(); uint64_t count = 1; double t = 1;
        const bool heard = play(*p, count, t, 15, true) > .2f;
        play(*p, count, t, 1, false); t += day - 12;
        float after = 0;
        if (returns) { play(*p, count, t, .005, true); after = play(*p, count, t, 12, false); ok &= after > .2f; after = play(*p, count, t, 12, false); }
        else after = play(*p, count, t, 24, false);
        ok &= heard && after == 0;
    }
    printf("%s old audio stays silent a day later\n", ok ? "ok  " : "FAIL"); return ok;
}

/// The audio thread stands still for a second while packets keep coming: the queue holds them all.
static bool standstill()
{
    auto p = std::make_unique<Playout>(); uint64_t count = 1; double t = 1; play(*p, count, t, 2, true);
    for (double end = t + 1; t < end; t += 128 / 48000.)
        if (auto *q = p->beginPush()) { q->stream = 1; q->count = count++; q->rate = 48000; q->frames = 128; q->arrived = q->micros = t * 1e6; q->samples.fill(8000); p->endPush(); }
    play(*p, count, t, 1, true); const bool ok = p->overflow() == 0 && p->stats.lost == 0 && play(*p, count, t, 1, true) > .2f;
    printf("%s audio thread stands still for 1 s\n", ok ? "ok  " : "FAIL"); return ok;
}

int main()
{
    const std::vector<Case> cases = {
        {.name = "steady"},
        {.name = "drift +100 ppm", .ppm = 100, .seconds = 60, .maxTimingUs = 205},
        {.name = "drift -100 ppm", .ppm = -100, .seconds = 60, .maxTimingUs = 205},
        {.name = "44.1 kHz source", .srcRate = 44100},
        {.name = "96 kHz source", .srcRate = 96000, .srcBlock = 256},
        {.name = "48 into 44.1 kHz", .outRate = 44100},
        {.name = "15 kHz tone, drift", .ppm = 60, .freq = 15000, .maxErrDb = -50},
        {.name = "block 64", .outBlock = 64},
        {.name = "block 1024", .outBlock = 1024},
        {.name = "Wi-Fi bursts of 100 ms", .burstMs = 100},
        {.name = "delay below the bursts", .burstMs = 100, .delayMs = 60, .maxDropouts = 400, .minDropouts = 50, .maxTimingUs = 1e9, .maxErrDb = 99},
        {.name = "1% loss", .loss = .01, .maxDropouts = 160, .minDropouts = 50},
        {.name = "network out for 0.5 s", .outageAt = 8, .outageLen = .5, .maxDropouts = 1, .minDropouts = 1},
        {.name = "sender pauses 0.3 s", .pauseAt = 8, .pauseLen = .3, .maxDropouts = 1, .minDropouts = 1},
        {.name = "timeline +80 ms", .shiftAt = 8, .shiftMs = 80, .maxDropouts = 1, .maxSeeks = 2},
        {.name = "timeline -80 ms", .shiftAt = 8, .shiftMs = -80, .maxSeeks = 2, .minSeeks = 1},
        {.name = "delay 200 to 350 ms", .newDelayAt = 8, .newDelayMs = 350, .maxSeeks = 1, .minSeeks = 1},
        {.name = "delay 350 to 100 ms", .delayMs = 350, .newDelayAt = 8, .newDelayMs = 100, .maxSeeks = 1, .minSeeks = 1},
        {.name = "new stream, cut 1", .newStreamAt = 8},
        {.name = "new stream, cut 2", .newStreamAt = 8.0163},
        {.name = "new stream, cut 3", .newStreamAt = 8.0347},
        {.name = "new stream, cut 4", .newStreamAt = 8.0511},
        {.name = "sender vanishes", .stopAt = 8, .maxDropouts = 1, .minDropouts = 1},
        // Late packets: the playout keeps each packet's place, so one that comes after a newer one still plays if it is in time
        {.name = "jitter 15 ms, in order", .jitterMs = 15},
        {.name = "jitter 50 ms, in order", .jitterMs = 50},
        {.name = "jitter 15 ms, overtaking", .jitterMs = 15, .unordered = true},
        {.name = "jitter 50 ms, overtaking", .jitterMs = 50, .unordered = true},
        {.name = "overtaking and 1% loss", .jitterMs = 15, .loss = .01, .unordered = true, .maxDropouts = 160, .minDropouts = 50},
        {.name = "2% sent twice", .jitterMs = 15, .twice = .02},
        {.name = "overtaking, sent twice", .jitterMs = 15, .unordered = true, .twice = .02},
        {.name = "overtaking, new stream", .jitterMs = 15, .unordered = true, .newStreamAt = 8},
        {.name = "overtaking, timeline +80", .jitterMs = 15, .unordered = true, .shiftAt = 8, .shiftMs = 80, .maxDropouts = 1, .maxSeeks = 2},
        // Link's packets need not all be the same size: chunks restart where the time stamps jump
        {.name = "sizes 128/32, overtaking", .srcBlock = 128, .jitterMs = 15, .unordered = true, .altBlock = 32},
        {.name = "sizes 16-640, overtaking", .jitterMs = 15, .unordered = true, .randomBlock = true},
        {.name = "sizes 16-640, jitter 50 ms", .jitterMs = 50, .unordered = true, .randomBlock = true},
        {.name = "sizes 16-640, 1% loss", .jitterMs = 15, .loss = .01, .unordered = true, .randomBlock = true, .maxDropouts = 60, .minDropouts = 10},
        {.name = "sizes 128/32, sent twice", .srcBlock = 128, .jitterMs = 15, .unordered = true, .twice = .02, .altBlock = 32},
        {.name = "sizes 16-640, new stream", .jitterMs = 15, .unordered = true, .randomBlock = true, .newStreamAt = 8},
        {.name = "overtaking, Delay too short", .jitterMs = 30, .delayMs = 12, .unordered = true, .maxDropouts = 2000, .minDropouts = 1, .maxTimingUs = 1e9, .maxErrDb = 99},
    };
    int failed = 0;
    for (const auto &c : cases) failed += !run(c);
    failed += !oldAudio(); failed += !standstill();
    printf("%zu cases, %d failed\n", cases.size() + 2, failed);
    return failed != 0;
}
