// SPDX-License-Identifier: GPL-2.0-or-later
// When Receive connects afresh, over the network code. The waits of 12 and 60 s are shortened to 3 and 8.
#include "../LinkReceiver.h"
#include <ableton/LinkAudio.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <optional>
using namespace std::chrono; using namespace std::chrono_literals;
using linkreceive::Status;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

struct Sender   // a peer with one channel
{
    enum Kind { Nothing, Tone, Silence, Unusable };
    Sender(const char *name) : link(120, name) { link.enable(true); link.enableLinkAudio(true); sink.emplace(link, "Out", 256); }
    void feed()
    {
        if (kind == Nothing || !sink) return;
        ableton::LinkAudioSink::BufferHandle b(*sink); if (!b) return;
        for (int i = 0; i < 256; ++i) b.samples[i] = kind == Tone ? int16_t(8000) : int16_t(0);
        const auto st = link.captureAudioSessionState();
        b.commit(st, st.beatAtTime(link.clock().micros(), 4.), 4., 128, 2, kind == Unusable ? 4000 : 48000);   // Receive takes 8 kHz and up
    }
    ableton::LinkAudio link; std::optional<ableton::LinkAudioSink> sink; Kind kind = Nothing;
};

int main()
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    linkreceive::LinkReceiver::waits = {3000ms, 8000ms};
    // Seven receivers side by side, each with a sender of its own
    constexpr int N = 7;
    const char *names[] = {"Mute", "Broken", "Stops", "Leaves", "Silent", "Late", "Flaps"};
    std::unique_ptr<Sender> tx[N]; linkreceive::LinkReceiver rx[N];
    std::vector<double> resets[N]; float peak[N]{}; int dips = 0; double dipsFrom = 1e9, firstDip = 0;
    double latest = 0, latestAt = 0;   // how far this loop fell behind: a busy computer, not the network
    // One after the other, and until they have found each other: of peers that start at the same moment Link can leave
    // some alone, see docs/TESTING.md. The receivers then join a session that is older than they are
    for (int i = 0; i < N; ++i) { tx[i] = std::make_unique<Sender>(names[i]); std::this_thread::sleep_for(60ms); }
    const auto together = [&] { return std::all_of(std::begin(tx), std::end(tx), [&](auto &t) { return t->link.numPeers() == size_t(N - 1); }); };
    for (int i = 0; i < 200 && !together(); ++i) std::this_thread::sleep_for(50ms);
    CHECK(together());
    tx[1]->kind = Sender::Unusable; tx[2]->kind = tx[3]->kind = tx[5]->kind = tx[6]->kind = Sender::Tone; tx[4]->kind = Sender::Silence;
    for (int i = 0; i < N; ++i) { auto &r = rx[i]; r.setFormat(48000); r.setHostTempo(120); r.start(); r.setSlot(1); r.pin(1, {names[i], "Out"}); r.setEnabled(true); }
    const auto t0 = steady_clock::now(); long k = 0; float l[128], q[128];
    const auto now = [&] { return double(k) / 375; };
    // "Late" goes away, comes back, and sends 2 s after it was found. "Flaps" goes and comes back three times
    double lateFound = 0, flapAt = 0; int flaps = 0; bool flapGone = false;
    const auto script = [&] {
        const double t = now();
        if (tx[5] && t > 6 && t < 7) tx[5].reset();
        if (!tx[5] && t > 11) tx[5] = std::make_unique<Sender>(names[5]);
        if (t > 11 && lateFound == 0 && rx[5].status() == Status::Connecting) lateFound = t;
        if (lateFound > 0 && t > lateFound + 2) tx[5]->kind = Sender::Tone;
        const bool plays = rx[6].status() == Status::Receiving || rx[6].status() == Status::Gaps;
        if (!flapGone && flaps < 3 && t > 6 && plays && t > flapAt + 1) { tx[6].reset(); flapGone = true; flapAt = t; }
        if (flapGone && t > flapAt + 4) { tx[6] = std::make_unique<Sender>(names[6]); tx[6]->kind = Sender::Tone; flapGone = false; flapAt = t; ++flaps; }
    };
    const auto idOf = [&](const char *peer) { for (auto &c : tx[4]->link.channels()) if (c.peerName == peer) return std::optional(c.id); return std::optional<ableton::ChannelId>(); };
    const auto run = [&](double until) {
        for (; now() < until; ++k) {
            const auto due = t0 + nanoseconds(k * 2666667L);
            std::this_thread::sleep_until(due);
            const double late = duration<double, std::milli>(steady_clock::now() - due).count();
            if (late > latest) { latest = late; latestAt = now(); }
            script();
            for (auto &t : tx) if (t) t->feed();
            for (int i = 0; i < N; ++i) {
                rx[i].process(l, q, 128, 0.2, linkreceive::Align::Time);
                peak[i] *= 0.99f; for (float v : l) peak[i] = std::max(peak[i], std::fabs(v));
                while (resets[i].size() < size_t(rx[i].peerResets())) resets[i].push_back(now());
            }
            if (now() > dipsFrom && rx[3].status() != Status::Receiving && rx[3].status() != Status::Gaps && !dips++) firstDip = now();
        }
    };
    const auto shown = [&](int i) { std::string s; for (double t : resets[i]) s += " " + std::to_string(t).substr(0, 4); return s.empty() ? std::string(" none") : s; };
    const auto playing = [&](int i) { return rx[i].status() == Status::Receiving || rx[i].status() == Status::Gaps; };

    run(6); CHECK(playing(2) && playing(3) && playing(4)); CHECK(!playing(0) && !playing(1)); dipsFrom = 6;
    CHECK(rx[4].lost() == 0);
    tx[2]->kind = Sender::Nothing;                       // a working channel stops
    run(24);
    CHECK(resets[0].size() == 3);                        // never sent: after 3 s, then every 8
    CHECK(resets[1].size() == 3);                        // sends what can't be used: the same
    CHECK(resets[2].size() >= 2);
    for (int i : {0, 1, 2}) for (size_t n = 1; n < resets[i].size(); ++n) CHECK(resets[i][n] - resets[i][n - 1] >= 8);
    CHECK(resets[4].empty() && playing(4));              // silence is audio
    CHECK(resets[3].empty() && dips == 0);               // the others did not disturb this one
    CHECK(rx[1].rejected() > 0 && rx[0].rejected() == 0 && rx[0].reconnects() > 0);
    tx[0]->kind = tx[1]->kind = tx[2]->kind = Sender::Tone;   // audio comes after all
    dipsFrom = 1e9; const auto oldId = idOf(names[3]); tx[3].reset();   // and one leaves, for longer than the first wait
    run(29);
    CHECK(playing(0) && playing(1) && playing(2)); CHECK(peak[0] > .2f && peak[1] > .2f && peak[2] > .2f);
    CHECK(rx[3].status() == Status::Searching);
    tx[3] = std::make_unique<Sender>(names[3]); tx[3]->kind = Sender::Tone;
    const size_t before = resets[0].size(); tx[0]->kind = Sender::Nothing; const double quiet = now();
    run(37);
    const auto newId = idOf(names[3]); CHECK(oldId && newId && !(*oldId == *newId));   // same names, another channel to Link
    CHECK(playing(3) && resets[3].empty());              // back without a fresh peer
    CHECK(resets[4].empty() && peak[4] == 0);
    CHECK(resets[0].size() == before + 1);               // success clears the history: the short wait again
    if (resets[0].size() > before) CHECK(resets[0][before] - quiet > 2.5 && resets[0][before] - quiet < 5);
    CHECK(lateFound > 0 && playing(5) && resets[5].empty());
    run(45); CHECK(flaps == 3 && playing(6) && resets[6].empty());
    for (int i = 0; i < N; ++i) printf("  %-7s fresh connections at%s s\n", names[i], shown(i).c_str());
    printf("  %d dips of Leaves, the first at %.2f s. This loop was at most %.0f ms late, at %.2f s\n", dips, firstDip, latest, latestAt);
    printf("  Late was found at %.1f s and sent 2 s later\n", lateFound);
    for (auto &r : rx) r.stop();
    puts(bad ? "recovery test FAILED" : "recovery test passed"); return bad;
}
