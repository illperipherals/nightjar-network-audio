// SPDX-License-Identifier: GPL-2.0-or-later
// The real sender and receiver of both plug-ins and a third peer, in real time, over the network code.
// Other Link peers may be there and set the tempo, but no other channel called "Test Send": build the
// test with that name in LinkSender.cpp. Takes about a minute.
#include "../../linksend/LinkSender.h"
#include "../LinkReceiver.h"
#include <ableton/LinkAudio.hpp>
#include <algorithm>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#endif
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
using namespace std::chrono; using namespace std::chrono_literals;
using RS = linkreceive::Status; using SS = linksend::Status;
static int bad = 0;
int main()
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    ableton::LinkAudio live(120, "Live"); live.enable(true); live.enableLinkAudio(true);
    std::this_thread::sleep_for(2s);
    const double base = live.captureAppSessionState().tempo();
    printf("       session at %.2f BPM with %zu other peers, %zu channels\n", base, live.numPeers(), live.channels().size());
    std::optional<ableton::LinkAudioSink> main_, other;
    main_.emplace(live, "Main", 256); other.emplace(live, "Other", 256);
    linksend::LinkSender tx; linkreceive::LinkReceiver rx; int slot = 0; double txTempo = base, rxTempo = base;
    std::unique_ptr<linksend::LinkSender> tx2; std::unique_ptr<linkreceive::LinkReceiver> rx2; int slot2 = 0; float peak1 = 0, peak2 = 0; float l2[128], r2[128], q[128];
    tx.setFormat(48000, 128); rx.setFormat(48000); tx.start(); rx.start();
#ifdef __APPLE__
    {   // as a host's audio thread: 128 frames at 48 kHz
        mach_timebase_info_data_t b; mach_timebase_info(&b); const auto ms = [&](double v) { return uint32_t(v * 1e6 * b.denom / b.numer); };
        thread_time_constraint_policy_data_t c{ms(2.667), ms(0.5), ms(2.0), 1};
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY, reinterpret_cast<thread_policy_t>(&c), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
    }
#endif
    const auto t0 = steady_clock::now(); long k = 0; float l[128], r[128], s[128];
    bool feeding = true;
    auto feed = [&](std::optional<ableton::LinkAudioSink> &sink) {
        if (!sink) return; ableton::LinkAudioSink::BufferHandle b(*sink); if (!b) return;
        for (int i = 0; i < 256; ++i) b.samples[i] = int16_t(i * 20);
        auto st = live.captureAudioSessionState(); b.commit(st, st.beatAtTime(live.clock().micros(), 4.), 4., 128, 2, 48000); };
    // Link's threads have normal priority, so a busy computer makes gaps. They are counted, not failed:
    // this test is about what goes where. playout_test and the device tell how smooth it is.
    int stalls = 0, gapped = 0; double worst = 0;
    auto plays = [&](const linkreceive::LinkReceiver &x) { gapped += x.status() == RS::Gaps; return x.status() == RS::Receiving || x.status() == RS::Gaps; };
    auto until = [&](const char *what, double limit, std::function<bool()> ok, double hold = 0) {
        const long start = k; long since = -1;
        while (true) {
            std::this_thread::sleep_until(t0 + nanoseconds(k++ * 2666667L));
            if (const double ms = duration<double, std::milli>(steady_clock::now() - t0).count() - double(k - 1) * 2.666667; ms > 10) { ++stalls; worst = std::max(worst, ms); }
            for (int i = 0; i < 128; ++i) s[i] = 0.3f * std::sin(float(k * 128 + i) * 0.05f);
            tx.noteHostContext(0, true, txTempo); rx.setHostTempo(rxTempo); rx.setSlot(slot);
            tx.process(s, s, 128, 1); rx.process(l, r, 128, 0.2, linkreceive::Align::Time);
            peak1 *= 0.99f; peak2 *= 0.99f; for (float v : l) peak1 = std::max(peak1, std::fabs(v));
            if (tx2) { tx2->noteHostContext(0, true, txTempo); for (int i = 0; i < 128; ++i) q[i] = s[i] / 3; tx2->process(q, q, 128, 1); }
            if (rx2) { rx2->setHostTempo(rxTempo); rx2->setSlot(slot2); rx2->process(l2, r2, 128, 0.2, linkreceive::Align::Time); for (float v : l2) peak2 = std::max(peak2, std::fabs(v)); }
            if (feeding) feed(main_); feed(other);
            if (ok()) { if (since < 0) since = k; } else since = -1;
            if (since >= 0 && (k - since) / 375. >= hold) { printf("%5.1fs ok    %s (%.1fs)\n", k / 375., what, (k - start) / 375.); return; }
            if ((k - start) / 375. > limit) { printf("%5.1fs FAILED %s: rx=%d tx=%d slot=\"%s\" suggest=%d rx2=%d\n", k / 375., what, int(rx.status()), int(tx.status()), rx.slotText(slot).c_str(), rx.suggestedDelay(), rx2 ? int(rx2->status()) : -1); ++bad; return; }
        } };
    auto slotOf = [&](const std::string &t) { for (int i = 0; i <= 16; ++i) if (rx.slotText(i) == t) return i; return -1; };
    until("both off", 1, [&] { return tx.status() == SS::Off && rx.status() == RS::Off; });
    tx.setEnabled(true); rx.setEnabled(true);
    until("auto picks Live, not our own sender", 10, [&] { return plays(rx); });
    until("send waits without a listener", 3, [&] { return tx.status() == SS::Waiting; }, 1);
    until("three channels and Auto go round", 5, [&] {
        int n = 1; while (n < 16 && rx.slotText(n) != "Auto") ++n;   // other devices' channels are in the round too
        for (int i = n; i <= 16; ++i) if (rx.slotText(i) != rx.slotText(i % n)) return false;
        return n >= 4 && slotOf("Main - Live") > 0 && slotOf("Other - Live") > 0 && slotOf("Test Send - Maschine+") > 0; });
    until("a delay is suggested", 15, [&] { return rx.suggestedDelay() >= 20; });
    printf("       suggested %d ms\n", rx.suggestedDelay());
    slot = slotOf("Other - Live");
    until("receives Other", 6, [&] { return plays(rx) && rx.slotText(slot) == "Other - Live" && rx.pinned().channel == "Other"; }, 1);
    other.reset();
    until("a lost channel shows as offline", 10, [&] { return rx.slotText(slot) == "Offline: Other - Live" && rx.status() == RS::Searching; }, 1);
    { bool twice = false; for (int i = 1; i <= 16; ++i) twice |= i != slot && rx.slotText(i) == "Offline: Other - Live"; if (!twice) { puts("FAILED offline channel is not in the round"); ++bad; } }
    other.emplace(live, "Other", 256);
    until("and comes back by itself", 10, [&] { return plays(rx) && rx.slotText(slot) == "Other - Live"; }, 1);
    slot = slotOf("Test Send - Maschine+");
    until("send has a listener", 8, [&] { return tx.status() == SS::Sending && plays(rx); }, 1);
    txTempo = rxTempo = base - 20;
    until("both warn about the tempo", 4, [&] { return tx.status() == SS::TempoDiffers && rx.status() == RS::TempoDiffers; }, 0.5);
    txTempo = rxTempo = base;
    until("and stop warning", 2, [&] { return tx.status() == SS::Sending && plays(rx); }, 0.5);
    if (std::fabs(live.captureAppSessionState().tempo() - base) > 0.01) { puts("FAILED the session's tempo changed"); ++bad; }
    int autoSlot = 0; for (int i = 1; i <= 16; ++i) if (rx.slotText(i) == "Auto") { autoSlot = i; break; }
    slot = autoSlot;
    until("a later Auto slot is Auto", 8, [&] { return plays(rx) && rx.pinned().empty() && tx.status() == SS::Waiting; }, 1);
    other.reset();
    until("and stays Auto when the list changes", 3, [&] { return rx.slotText(slot) == "Auto" && plays(rx); }, 1.5);
    other.emplace(live, "Other", 256);
    // several senders: one device, a channel each, and each one's own audio
    auto names = [&] { std::vector<std::string> v; for (auto &c : live.channels()) if (c.peerName == "Maschine+") v.push_back(c.name); std::sort(v.begin(), v.end()); return v; };
    auto peersOf = [&] { std::vector<ableton::PeerId> v; for (auto &c : live.channels()) if (c.peerName == "Maschine+") v.push_back(c.peerId); return v; };
    using V = std::vector<std::string>;
    tx2 = std::make_unique<linksend::LinkSender>(); tx2->setFormat(48000, 128); tx2->start(); tx2->setEnabled(true);
    until("a second sender gets a number", 5, [&] { return names() == V{"Test Send", "Test Send 2"} && tx2->number() == 2 && tx.number() == 0; });
    if (auto p = peersOf(); p.size() != 2 || !(p[0] == p[1])) { puts("FAILED two senders are two devices"); ++bad; }
    tx2->setName(1);
    until("it can be renamed", 5, [&] { return names() == V{"Drums", "Test Send"} && tx2->number() == 0; });
    rx2 = std::make_unique<linkreceive::LinkReceiver>(); rx2->setFormat(48000); rx2->start(); rx2->pin(5, {"Maschine+", "Drums"}); slot2 = 5; rx2->setSlot(5); rx2->setEnabled(true);
    slot = slotOf("Test Send - Maschine+");
    until("two receivers play two channels", 10, [&] { return plays(rx) && plays(*rx2) && tx.status() == SS::Sending && tx2->status() == SS::Sending; }, 2);
    until("each with its own audio", 3, [&] { return peak1 > 0.25f && peak1 < 0.35f && peak2 > 0.05f && peak2 < 0.15f; }, 1);
    until("the details are filled in", 5, [&] { return rx.peers() >= 2 && rx.streamRate() == 48000 && rx.reserve() > 0 && std::fabs(rx.sessionTempo() - base) < 0.01 && tx.peers() >= 2; });
    slot = slotOf("Drums - Maschine+");
    until("two receivers play one channel", 10, [&] { return rx.pinned().channel == "Drums" && plays(rx) && plays(*rx2) && tx.status() == SS::Waiting; }, 2);
    rx.setEnabled(false);
    until("one leaves, the other plays on", 12, [&] { return rx.status() == RS::Off && plays(*rx2) && peak2 > 0.05f; }, 3);
    if (rx2->gaps() != 0) { printf("       note: %d gaps in the second receiver\n", rx2->gaps()); }
    tx.setEnabled(false);
    until("the first sender leaves, the second sends on", 5, [&] { return names() == V{"Drums"} && tx2->status() == SS::Sending && plays(*rx2); }, 2);
    tx.setName(1); tx.setEnabled(true);
    until("back under a taken name", 5, [&] { return names() == V{"Drums", "Drums 2"} && tx.number() == 2; });
    tx2->setEnabled(false); tx.setEnabled(false);
    until("both gone, no device left", 8, [&] { return names().empty() && rx2->status() == RS::Searching; });
    for (int i = 0; i < 6; ++i) { tx.setEnabled(i % 2 == 0); tx2->setEnabled(i % 2 == 0); until("on and off together", 3, [&] { return i % 2 ? tx.status() == SS::Off && tx2->status() == SS::Off : names().size() == 2; }); }
    rx2->stop();
    rx.setEnabled(false);   // a saved project with a channel nobody offers
    until("off again", 3, [&] { return rx.status() == RS::Off; });
    slot = 3; rx.setSlot(3); rx.pin(3, {"Nobody", "Ghost"}); rx.setEnabled(true);
    until("a saved channel survives and is shown offline", 8, [&] { return rx.slotText(3) == "Offline: Ghost - Nobody" && rx.status() == RS::Searching && rx.pinned().channel == "Ghost"; }, 2);
    // the channel stays, its audio stops: Receive connects afresh, once, keeps its slot and goes on with the audio
    rx.setEnabled(false); slot = 2; rx.setSlot(2); rx.pin(2, {"Live", "Main"}); until("off once more", 3, [&] { return rx.status() == RS::Off; }); rx.setEnabled(true);
    until("receives Main again", 8, [&] { return plays(rx) && rx.slotText(2) == "Main - Live"; }, 2);
    feeding = false; int opened = 0; bool was = true;
    until("the audio stops", 5, [&] { return rx.status() == RS::Connecting; });
    until("a fresh connection, the same slot", 16, [&] { const bool is = rx.status() != RS::Searching; opened += was && !is; was = is; return opened == 1 && is && rx.slotText(2) == "Main - Live"; }, 1);
    feeding = true; until("and the audio is back", 8, [&] { return plays(rx); }, 2);
    tx.stop(); rx.stop(); tx2->stop();
    printf("       this computer ran late in %d blocks, %.0f ms at worst; \"Gaps\" in %d checks\n", stalls, worst, gapped);
    puts(bad ? "feature test FAILED" : "feature test passed"); return bad;
}
