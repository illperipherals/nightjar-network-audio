// SPDX-License-Identifier: GPL-2.0-or-later
// The delay that sets itself, alone and shared by several Receives.
#include "../AutoDelay.h"
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>
using namespace linkreceive;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)
struct One {
    AutoDelay a; double delay; int jumps = 0;
    One(SharedDelay &s, double d) : a(s), delay(d) {}
    void run(double s, int advice, bool gaps = false) { for (int i = 0; i < int(s * 10); ++i) if (const int to = a.update(.1, advice, delay, gaps)) { delay = to; ++jumps; } }
};
int main()
{
    {   // down once, after a minute
        SharedDelay s; One a(s, 200);
        a.run(30, 0); CHECK(a.jumps == 0);                         // nothing known
        a.run(49, 60); CHECK(a.delay == 200); a.run(2, 60); CHECK(a.delay == 60 && a.jumps == 1);
        a.run(300, 30); CHECK(a.delay == 60);                      // not again
        a.run(60, 90); CHECK(a.delay == 60);                       // nor up without gaps
        a.run(1, 90, true); CHECK(a.delay == 90 && a.jumps == 2);
        a.run(5, 150, true); CHECK(a.delay == 90); a.run(5, 150, true); CHECK(a.delay == 150);   // not at every gap
        a.run(60, 100, true); CHECK(a.delay == 150);               // lost packets: a longer delay is no help
        CHECK(a.a.take(70) == 70); a.delay = 70; a.run(100, 40); CHECK(a.delay == 70);
    }
    { SharedDelay s; One a(s, 200); a.run(100, 190); CHECK(a.jumps == 0); a.run(100, 60); CHECK(a.jumps == 0); }   // not worth a jump
    { SharedDelay s; One a(s, 200); a.run(40, 60); a.run(1, 0); a.run(40, 60); CHECK(a.jumps == 0); a.run(11, 60); CHECK(a.delay == 60); }   // a new stream measures anew
    { SharedDelay s; One a(s, 199.6); a.run(1, 100); CHECK(a.jumps == 0); }
    {   // several stay together
        SharedDelay s; One a(s, 200), b(s, 200);
        for (int i = 0; i < 600; ++i) { a.run(.1, 60); b.run(.1, 80); } CHECK(a.delay == 80 && b.delay == 80);   // what the slowest needs
        auto c = std::make_unique<One>(s, 200); c->run(.1, 0); CHECK(c->delay == 80);   // a new one joins at once
        c->run(.1, 120, true); a.run(.1, 60); b.run(.1, 80); CHECK(a.delay == 120 && b.delay == 120 && c->delay == 120);
        c.reset(); a.run(100, 60); CHECK(a.delay == 120);
        a.a.leave(); b.a.leave(); CHECK(s.delay == 0 && s.members == 0); for (auto &t : s.taken) CHECK(!t);
        One d(s, 150); d.run(1, 0); CHECK(d.delay == 150 && s.delay == 150);   // from its own delay
    }
    {   // more than there are places
        SharedDelay s; std::vector<std::unique_ptr<One>> all; for (int i = 0; i < 70; ++i) all.push_back(std::make_unique<One>(s, 200));
        for (int i = 0; i < 521; ++i) for (auto &o : all) o->run(.1, 60);
        for (auto &o : all) CHECK(o->delay == 60);
        all.clear(); CHECK(s.members == 0 && s.delay == 0);
    }
    {   // Maschine may run its sounds on several threads
        SharedDelay s; std::vector<std::unique_ptr<One>> all; for (int i = 0; i < 4; ++i) all.push_back(std::make_unique<One>(s, 200));
        std::vector<std::thread> t; for (int i = 0; i < 4; ++i) t.emplace_back([&, i] { for (int k = 0; k < 20000; ++k) all[size_t(i)]->run(.1, 50 + 10 * i + k % 7, k % 50 == 0); });
        for (auto &x : t) x.join();
        for (auto &o : all) o->run(.1, 0);
        for (auto &o : all) { o->run(.1, 0); CHECK(o->delay == all[0]->delay); }
    }
    puts(bad ? "auto delay test FAILED" : "auto delay test passed"); return bad;
}
