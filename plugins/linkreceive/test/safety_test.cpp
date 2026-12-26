// SPDX-License-Identifier: GPL-2.0-or-later
// Three Sends and two Receives, each on an audio thread of its own, while another thread switches, renames
// and turns them quickly. In process() none may allocate, free, lock, wait or write (tests/mac/realtime_guard.cpp).
#include "../../linksend/LinkSender.h"
#include "../LinkReceiver.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>
#ifdef WITHOUT_GUARD   // for the thread and memory checkers
static void guardEnter() {} static void guardLeave() {} static int guardCount() { return 0; } static void guardReset() {} static void guardPrint() {}
#else
extern "C" { void guardEnter(); void guardLeave(); int guardCount(); void guardReset(); void guardPrint(); }
#endif
using namespace std::chrono; using namespace std::chrono_literals;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

int main()
{
#ifndef WITHOUT_GUARD
    {   // the guard itself: does it see each kind?
        std::mutex m; void *volatile p = nullptr; int n = 0; const auto sees = [&](const char *what, auto &&act) { guardReset(); guardEnter(); act(); guardLeave(); if (guardCount() == 0) { printf("FAILED the guard misses %s\n", what); ++bad; } else ++n; };
        sees("malloc", [&] { p = malloc(100); }); sees("free", [&] { free(p); });
        sees("new", [&] { p = new int[1000]; }); sees("delete", [&] { delete[] static_cast<int *>(p); });
        sees("a vector", [&] { std::vector<float> v(size_t(rand() % 10 + 1000)); p = v.data(); });
        sees("std::mutex", [&] { std::lock_guard<std::mutex> l(m); }); sees("a sleep", [&] { std::this_thread::sleep_for(1us); });
        guardReset(); p = malloc(1); free(p); CHECK(guardCount() == 0);   // other threads, other times
        printf("the guard sees %d kinds\n", n); guardReset();
    }
#endif
    linksend::LinkSender tx[3]; linkreceive::LinkReceiver rx[2];
    std::atomic<bool> over{false}; std::atomic<long> blocks{0}, sounded{0}; std::atomic<double> delay{0.2}; std::atomic<int> align{0}, frames{128};
    for (int i = 0; i < 3; ++i) { tx[i].setFormat(48000, 256); tx[i].setName(1 + i); tx[i].start(); tx[i].setEnabled(true); }
    for (int i = 0; i < 2; ++i) { rx[i].setFormat(48000); rx[i].start(); rx[i].setSlot(1); rx[i].pin(1, {"Maschine+", i ? "Percussion" : "Drums"}); rx[i].setEnabled(true); }
    const auto t0 = steady_clock::now();
    std::vector<std::thread> audio;
    for (int i = 0; i < 5; ++i) audio.emplace_back([&, i] {
        float l[256], r[256]; double t = 0;
        while (!over) {
            const int n = frames; t += n / 48000.; std::this_thread::sleep_until(t0 + duration_cast<nanoseconds>(duration<double>(t)));
            for (int k = 0; k < n; ++k) l[k] = r[k] = 0.3f * std::sin(float(k) * 0.05f);
            bool sound = false;
            guardEnter();
            if (i < 3) { tx[i].noteHostContext(0, true, 120); tx[i].process(l, r, n, 1); }
            else { rx[i - 3].setHostTempo(120); sound = rx[i - 3].process(l, r, n, delay, linkreceive::Align(align.load()));
                   const linkreceive::Catch::Event e{n / 3, linkreceive::Catch::Kind(blocks % 5), int(blocks % 16), 1}; rx[i - 3].perform(l, r, n, 1 << (blocks % 4), sound, &e, blocks % 7 == 0); }
            guardLeave();
            ++blocks; sounded += sound;
        } });
    std::this_thread::sleep_for(6s); const long steady = sounded; CHECK(steady > 100); CHECK(guardCount() == 0);
    unsigned g = 1; const auto dice = [&](int n) { g = g * 1103515245u + 12345u; return int(g >> 16) % n; };
    for (const auto end = steady_clock::now() + 12s; steady_clock::now() < end; std::this_thread::sleep_for(milliseconds(5 + dice(120)))) {
        switch (dice(8)) {
        case 0: case 1: tx[dice(3)].setEnabled(dice(3) > 0); break;
        case 2: rx[dice(2)].setEnabled(dice(3) > 0); break;
        case 3: tx[dice(3)].setName(dice(4)); break;
        case 4: rx[dice(2)].setSlot(dice(17)); break;
        case 5: delay = 0.02 * (1 + dice(30)); align = dice(3); break;
        case 6: frames = dice(2) ? 128 : 64 << dice(3); break;
        case 7: { auto &x = rx[dice(2)]; x.stop(); x.start(); auto &y = tx[dice(3)]; y.stop(); y.start(); break; }   // as when a project closes and opens
        }
    }
    CHECK(guardCount() == 0); frames = 128; delay = 0.2; align = 0;
    for (int i = 0; i < 3; ++i) { tx[i].setName(1 + i); tx[i].setEnabled(true); }
    for (int i = 0; i < 2; ++i) { rx[i].setSlot(1); rx[i].pin(1, {"Maschine+", i ? "Percussion" : "Drums"}); rx[i].setEnabled(true); }
    for (int i = 0; i < 150 && !(tx[0].number() == 0 && rx[0].status() >= linkreceive::Status::Receiving && rx[1].status() >= linkreceive::Status::Receiving); ++i) std::this_thread::sleep_for(100ms);
    CHECK(rx[0].status() >= linkreceive::Status::Receiving && rx[1].status() >= linkreceive::Status::Receiving);   // all still work
    over = true; for (auto &t : audio) t.join();
    printf("%ld blocks, %ld of them with sound, %d forbidden calls\n", blocks.load(), sounded.load(), guardCount()); guardPrint();
    CHECK(guardCount() == 0);
    puts(bad ? "safety test FAILED" : "safety test passed"); return bad;
}
