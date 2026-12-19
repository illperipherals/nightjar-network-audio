// SPDX-License-Identifier: GPL-2.0-or-later
// Opening a project again: the host starts the new senders before it ends the old ones, which still have the names.
#include "../../linksend/LinkSender.h"
#include <ableton/LinkAudio.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>
using namespace std::chrono; using namespace std::chrono_literals;
using Sender = std::unique_ptr<linksend::LinkSender>; using V = std::vector<std::string>;
int main()
{
    int bad = 0; ableton::LinkAudio live(120, "Live"); live.enable(true); live.enableLinkAudio(true);
    std::vector<Sender *> all; V seen;
    auto names = [&] { V v; for (auto &c : live.channels()) if (c.peerName == "Maschine+") v.push_back(c.name); std::sort(v.begin(), v.end()); return v; };
    auto until = [&](const char *what, double limit, std::function<bool()> ok, double hold = 0) {
        const auto t0 = steady_clock::now(); auto since = t0; bool was = false;
        while (duration<double>(steady_clock::now() - t0).count() < limit) {
            for (auto *s : all) if (*s) (*s)->noteHostContext(0, true, 120);
            seen = names(); const bool is = ok(); if (is && !was) since = steady_clock::now(); was = is;
            if (is && duration<double>(steady_clock::now() - since).count() >= hold) { printf("ok     %s\n", what); return; }
            std::this_thread::sleep_for(5ms);
        }
        printf("FAILED %s:", what); for (auto &n : seen) printf(" \"%s\"", n.c_str()); puts(""); ++bad; };
    auto make = [&](Sender &s) { s = std::make_unique<linksend::LinkSender>(); s->setFormat(48000, 128); s->setName(1); s->start(); s->setEnabled(true); };
    Sender a, b, c, d; all = {&a, &b, &c, &d};
    make(a); until("the first is Drums", 5, [&] { return seen == V{"Drums"}; });
    make(b); until("the second is Drums 2", 5, [&] { return seen == V{"Drums", "Drums 2"} && b->number() == 2; });
    make(c); until("the project opens again", 5, [&] { return c->number() == 3; });
    make(d); until("with both senders", 5, [&] { return d->number() == 4; });
    b.reset(); a.reset();
    until("the new ones take over the names, in order", 4, [&] { return seen == V{"Drums", "Drums 2"} && c->number() == 0 && d->number() == 2; }, 1);
    until("time passes", 7, [&] { return true; }, 6);
    c.reset();   // a user removes the first one
    until("later on, the second keeps its name", 4, [&] { return seen == V{"Drums 2"} && d->number() == 2; }, 2);
    d.reset(); until("all gone", 5, [&] { return seen.empty(); });
    puts(bad ? "name test FAILED" : "name test passed"); return bad;
}
