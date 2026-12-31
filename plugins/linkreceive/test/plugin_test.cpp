// SPDX-License-Identifier: GPL-2.0-or-later
// The two plug-ins as a host sees them: names, states, readouts, the suggested delay, bit-exact audio.
// Link runs for real; the host is this file. Built by scripts/test-mac.sh.
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "../../linkshared/Readouts.h"
#include "../../linksend/SoundName.h"
#include "../AutoDelay.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include <dlfcn.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace std::chrono;
FUnknown *newSend();   // plugin_test_send.cpp
FUnknown *newReceive();
constexpr int linksendSoundNames() { return 52; }   // kSoundNames in LinkSender.h
extern "C" { void guardEnter(); void guardLeave(); int guardCount(); void guardPrint(); }   // tests/mac/realtime_guard.cpp
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

// Maschine's knobs: what comes out of process() is only shown, an edit moves the knob itself.
struct Knobs : IComponentHandler {
    std::vector<double> at = std::vector<double>(32, 0.); std::vector<ParamID> edited; int open = 0; std::thread::id ui = std::this_thread::get_id(); IEditController *back = nullptr;
    tresult PLUGIN_API beginEdit(ParamID) override { ++open; return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue v) override
    {
        CHECK(open == 1 && std::this_thread::get_id() == ui); at[id] = v; edited.push_back(id);
        if (back) back->setParamNormalized(id, v);   // some hosts do, and it must not edit again
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID) override { --open; return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    tresult PLUGIN_API queryInterface(const TUID, void **o) override { *o = nullptr; return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

struct Host {
    IPtr<IComponent> component; FUnknownPtr<IAudioProcessor> audio{nullptr}; FUnknownPtr<IEditController> edit{nullptr};
    ParameterChanges in{32}, out{32}; EventList notes; float a[2][128]{}, b[2][128]{}; bool effect; unsigned counted = 0; std::vector<double> value = std::vector<double>(32, 0.); double tempo = 120;
    Knobs knobs;
    Host(FUnknown *u, bool fx) : effect(fx)
    {
        IComponent *c = nullptr; u->queryInterface(IComponent::iid, reinterpret_cast<void **>(&c)); u->release(); component = owned(c);
        static HostApplication app; component->initialize(&app);
        audio = FUnknownPtr<IAudioProcessor>(component); edit = FUnknownPtr<IEditController>(component);
        ProcessSetup s{kRealtime, kSample32, 128, 48000}; audio->setupProcessing(s);
        if (fx) component->activateBus(kAudio, kInput, 0, true);
        component->activateBus(kAudio, kOutput, 0, true); component->setActive(true); audio->setProcessing(true);
        for (int i = 0; i < edit->getParameterCount(); ++i) { ParameterInfo p; edit->getParameterInfo(i, p); value[p.id] = knobs.at[p.id] = p.defaultNormalizedValue; }
        edit->setComponentHandler(&knobs); knobs.back = edit;
    }
    ~Host() { edit->setComponentHandler(nullptr); audio->setProcessing(false); component->setActive(false); audio = nullptr; edit = nullptr; component->terminate(); }
    void turn(ParamID id, double v) { int32 i = 0; in.addParameterData(id, i)->addPoint(0, v, i); value[id] = knobs.at[id] = v; }
    void turnBy(ParamID id, double by) { turn(id, std::clamp(knobs.at[id] + by, 0., 1.)); }
    void note(int pitch, bool on, int at = 0) { Event e{}; e.sampleOffset = at; e.type = on ? Event::kNoteOnEvent : Event::kNoteOffEvent; if (on) { e.noteOn.pitch = int16(pitch); e.noteOn.velocity = .8f; } else e.noteOff.pitch = int16(pitch); notes.addEvent(e); }
    void block()
    {
        ProcessContext c{}; c.state = ProcessContext::kTempoValid | ProcessContext::kPlaying; c.tempo = tempo; c.sampleRate = 48000;
        float *pi[2] = {a[0], a[1]}, *po[2] = {b[0], b[1]}; AudioBusBuffers bi, bo; bi.numChannels = bo.numChannels = 2; bi.channelBuffers32 = pi; bo.channelBuffers32 = po;
        ProcessData d; d.processMode = kRealtime; d.symbolicSampleSize = kSample32; d.numSamples = 128; d.numInputs = effect; d.numOutputs = 1; d.inputs = effect ? &bi : nullptr; d.outputs = &bo;
        d.inputParameterChanges = &in; d.outputParameterChanges = &out; d.processContext = &c; d.inputEvents = &notes;
        // Every fourth block without the host's lists, which allocate, and watched by the guard
        const bool watched = in.getParameterCount() == 0 && ++counted % 4 == 0; if (watched) d.outputParameterChanges = nullptr;
        out.clearQueue(); if (watched) guardEnter(); audio->process(d); if (watched) guardLeave(); in.clearQueue(); notes.clear();
        for (int32 i = 0; i < out.getParameterCount(); ++i) { auto *q = out.getParameterData(i); int32 o; ParamValue v; q->getPoint(q->getPointCount() - 1, o, v); value[q->getParameterId()] = v; }
        for (int32 i = 0; i < out.getParameterCount(); ++i) { const ParamID id = out.getParameterData(i)->getParameterId(); edit->setParamNormalized(id, value[id]); }
    }
    std::string text(ParamID id) { String128 s; char t[128]; edit->getParamStringByValue(id, value[id], s); UString(s, 128).toAscii(t, 128); return t; }
};
static IPtr<MemoryStream> save(Host &h) { auto s = owned(new MemoryStream); h.component->getState(s); s->seek(0, IBStream::kIBSeekSet, nullptr); return s; }

int main()
{
    enum { Enable, Level, Status, Signal, Name, Devices, Tempo, Skipped };
    enum { RLevel = 1, Channel, Delay, Align, RStatus, Suggested, RSignal, RDevices, RTempo, Lost, Gaps, Reserve, Rate, LeftOut, Memory, CatchOn, Length, Pads, Loop, Keep, Kept };
    Host tx(newSend(), true), tx2(newSend(), true); Host rx(newReceive(), false);
    CHECK(tx.edit->getParameterCount() == 12); CHECK(rx.edit->getParameterCount() == 22);
#ifdef __APPLE__
    {   // as a host's audio thread: 128 frames at 48 kHz
        mach_timebase_info_data_t b; mach_timebase_info(&b); const auto ms = [&](double v) { return uint32_t(v * 1e6 * b.denom / b.numer); };
        thread_time_constraint_policy_data_t c{ms(2.667), ms(0.5), ms(2.0), 1};
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY, reinterpret_cast<thread_policy_t>(&c), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
    }
#endif
    double worst = 0;   // ms that this computer ran late
    // Link's own threads have normal priority: how long does this computer keep one waiting?
    std::atomic<bool> over{false}; std::atomic<double> held{0}; std::thread plain([&] { while (!over) { const auto w = steady_clock::now(); std::this_thread::sleep_for(2ms); held = std::max(held.load(), duration<double, std::milli>(steady_clock::now() - w).count() - 2); } });
    const auto t0 = steady_clock::now(); long k = 0, wrong = 0; unsigned seed = 1;
    auto run = [&](double limit, std::function<bool()> ok) {
        for (const long end = k + long(limit * 375); k < end; ++k) {
            std::this_thread::sleep_until(t0 + nanoseconds(k * 2666667L));
            worst = std::max(worst, duration<double, std::milli>(steady_clock::now() - t0).count() - k * 2.666667);
            for (int c = 0; c < 2; ++c) for (float &v : tx.a[c]) v = (float(seed = seed * 1664525u + 1013904223u) / 4294967296.f - .5f) * 1.9f;
            std::memcpy(tx2.a, tx.a, sizeof tx.a);
            tx.block(); tx2.block(); rx.block();
            wrong += std::memcmp(tx.a, tx.b, sizeof tx.a) != 0; wrong += std::memcmp(tx2.a, tx2.b, sizeof tx.a) != 0;
            if (ok && ok()) return true;
        }
        return !ok; };
    {   // a host that sends back what it was told, several blocks late
        linkshared::Readout r(5, 200); ParameterChanges none{4}; std::vector<double> told; int turns = 0;
        auto step = [&](int show, double back) { ParameterChanges in{4}, out{4}; int32 i = 0; if (back >= 0) in.addParameterData(5, i)->addPoint(0, back, i);
            const bool moved = r.send(show, &in, &out); if (out.getParameterCount()) { int32 o; ParamValue v; out.getParameterData(0)->getPoint(0, o, v); told.push_back(v); } return moved; };
        for (int k = 0; k < 40; ++k) turns += step(20 + k, -1);
        const size_t n = told.size(); for (size_t k = 0; k < n; ++k) turns += step(59, told[k]);
        CHECK(n == 40 && turns == 0); const size_t quiet = told.size(); for (int k = 0; k < 50; ++k) turns += step(59, 59. / 200);
        CHECK(turns == 0 && told.size() == quiet);     // no ping-pong
        CHECK(step(59, 59. / 200 + .0123)); CHECK(step(59, .9)); CHECK(!step(59, 59. / 200));
    }
    run(.2, nullptr);
    CHECK(tx.text(Name) == "Test Send" && tx.text(Status) == "Off" && tx.text(Tempo) == "--" && rx.text(Suggested) == "--");
    tx.turn(Name, 1. / 19); run(.1, nullptr); CHECK(tx.text(Name) == "Drums");
    {   // Sound Name goes before Channel Name, and Off gives the channel its old name back
        constexpr ParamID Sound = 11; constexpr double kStep = 1. / (linksendSoundNames() - 1);
        CHECK(tx.text(Sound) == "Off"); tx.turn(Sound, kStep); tx2.turn(Sound, kStep); run(.1, nullptr); CHECK(tx.text(Sound) == "Kick");
        tx.turn(Enable, 1); run(.5, nullptr); tx2.turn(Enable, 1); run(.5, nullptr); CHECK(tx2.text(Sound) == "Kick 2" && tx2.text(Name) == "Test Send");
        tx.turn(Sound, 1); tx2.turn(Sound, 0); run(.3, nullptr); CHECK(tx.text(Sound) == "Guitar" && tx.text(Name) == "Drums" && tx2.text(Sound) == "Off");
        tx.turn(Sound, 0); tx.turn(Enable, 0); tx2.turn(Enable, 0); run(.5, nullptr); CHECK(tx.text(Name) == "Drums");
    }
    {   // The exact name of a sound, from the file that Maschine's script writes. test-mac.sh runs this from a folder VST
        constexpr ParamID Sound = 11; constexpr double kStep = 1. / (linksendSoundNames() - 1);
        Dl_info me{}; dladdr(reinterpret_cast<void *>(&save), &me); std::string path = me.dli_fname; path = path.substr(0, path.rfind("/VST/")) + "/Nightjar Sound Name.txt";
        auto put = [&](const char *s) { FILE *f = fopen(path.c_str(), "wb"); CHECK(f); if (f) { fputs(s, f); fclose(f); } };
        put("Open Hat\nOpenHH Resonate 2\n"); Host a(newSend(), true), b(newSend(), true); remove(path.c_str()); Host c(newSend(), true);
        auto on = [&](Host &h, double step) { h.turn(Sound, step * kStep); h.turn(Enable, 1); for (int i = 0; i < 300; ++i) { a.block(); b.block(); c.block(); std::this_thread::sleep_for(2ms); } };
        CHECK(a.text(Sound) == "Off"); on(a, 8); on(b, 8); on(c, 8);
        CHECK(a.text(Sound) == "OpenHH Resonate 2" && b.text(Sound) == "OpenHH Resonate 2 2" && c.text(Sound) == "Open Hat");
        // another name is a turn away, and the exact one is still there; it stays with the project, and others don't get it
        on(b, 7); CHECK(b.text(Sound) == "Closed Hat"); on(b, 8); CHECK(b.text(Sound) == "OpenHH Resonate 2 2");
        auto kept = save(a); CHECK(c.component->setState(kept) == kResultOk); c.value[Sound] = 8 * kStep; on(c, 8); CHECK(c.text(Sound) == "OpenHH Resonate 2 3");
        const std::string with(kept->getData(), size_t(kept->getSize())); std::string without = with.substr(0, 12 + 12 * 12); CHECK(with.size() == without.size() + 12 + 17);
        MemoryStream old(without.data(), TSize(without.size())); CHECK(c.component->setState(&old) == kResultOk); on(c, 8); CHECK(c.text(Sound) == "Open Hat");
        std::string cut = with.substr(0, with.size() - 1); MemoryStream m(cut.data(), TSize(cut.size())); CHECK(b.component->setState(&m) == kResultOk); on(b, 8); CHECK(b.text(Sound) == "Open Hat 2");
        // what the script writes may be anything
        for (const char *s : {"", "Kick", "Kick\n", "Kick\nHalf", "Nothing\nName\n", "Off\nName\n", "Kick\n \n"}) CHECK(linksend::parseSoundName(s).step == 0);
        CHECK((linksend::parseSoundName("Snare Roll\n Kl\xC3\xA4ng\t1 \n") == linksend::SoundName{48, "Kl\xC3\xA4ng 1"}));
        CHECK(linksend::cleanName("a\xFF\xC3") == "a??" && linksend::cleanName(std::string(59, 'x') + "\xC3\xA4").size() == 59 && linksend::cleanName("\xED\xA0\x80") == "???");
        char16_t w[8]; linksend::toUtf16("K\xC3\xA4\xE2\x82\xAC", w, 8); CHECK(w[0] == 'K' && w[1] == 0xE4 && w[2] == 0x20AC && w[3] == 0); linksend::toUtf16("abcdefghij", w, 8); CHECK(w[6] == 'g' && w[7] == 0);
        for (auto *h : {&a, &b, &c}) h->turn(Enable, 0); on(a, 0);
        a.turn(Enable, 0); on(b, 0); b.turn(Enable, 0); a.block(); b.block(); std::this_thread::sleep_for(300ms);
        k = long(duration<double, std::milli>(steady_clock::now() - t0).count() / 2.666667) + 1; worst = 0;   // the others did not run meanwhile
    }
    tx.turn(Enable, 1); run(1, nullptr); tx2.turn(Name, 1. / 19); tx2.turn(Enable, 1); run(.5, nullptr);
    printf("names: %s, %s\n", tx.text(Name).c_str(), tx2.text(Name).c_str());
    // Auto leaves out our own Send, so choose it as a user would
    ParameterInfo ci; for (int i = 0; i < rx.edit->getParameterCount(); ++i) { ParameterInfo p; rx.edit->getParameterInfo(i, p); if (p.id == Channel) ci = p; }
    auto pick = [&](const char *want) { const double keep = rx.value[Channel]; for (int s = 0; s <= ci.stepCount; ++s) { rx.value[Channel] = double(s) / ci.stepCount; if (rx.text(Channel) == want) { rx.turn(Channel, rx.value[Channel]); return true; } } rx.value[Channel] = keep; return false; };
    {   // choosing a channel switches Receive on, its knob too; the late echo of Off doesn't switch it off, the user does
        auto edits = [&] { return std::count(rx.knobs.edited.begin(), rx.knobs.edited.end(), ParamID(Enable)); };
        run(.1, nullptr); CHECK(rx.text(Enable) == "Off"); rx.turn(Channel, 0); run(.1, nullptr); CHECK(rx.text(Enable) == "Off");   // the same one again
        rx.turn(Channel, 1. / ci.stepCount); run(.1, nullptr); CHECK(rx.text(Enable) == "On" && rx.knobs.at[Enable] == 1 && edits() == 1);
        rx.turn(Enable, 0); run(.1, nullptr); CHECK(rx.text(Enable) == "On"); run(.6, nullptr);
        rx.turn(Enable, 0); run(1, nullptr); CHECK(rx.text(Enable) == "Off" && rx.text(RStatus) == "Off");
        rx.turn(Channel, 2. / ci.stepCount); rx.turn(Enable, 0); run(.1, nullptr); CHECK(rx.text(Enable) == "Off");   // a host that sends both
        rx.turn(Channel, 1. / ci.stepCount); auto off = save(rx); run(1, nullptr); CHECK(rx.text(Enable) == "On");
        auto s2 = save(rx); std::string t(s2->getData(), size_t(s2->getSize())); CHECK(rx.component->setState(off) == kResultOk); rx.value[Enable] = 0; run(1, nullptr);
        CHECK(rx.text(Enable) == "Off" && rx.edit->getParamNormalized(Enable) == 0);   // a project that was saved off stays off
        rx.turn(Enable, 1); run(1, nullptr); CHECK(rx.text(Enable) == "On" && rx.text(Suggested) == "Auto" && rx.text(Delay).starts_with("200"));
    }
    CHECK(run(8, [&] { return pick("Drums 2 - Maschine+"); })); CHECK(pick("Drums - Maschine+")); run(1, nullptr); CHECK(rx.text(Channel) == "Drums - Maschine+");
    CHECK(run(10, [&] { return rx.text(RStatus) == "Receiving" && tx.text(Status) == "Sending"; }));
    {   // Delay sets itself, and Maschine's knob; a second Receive follows; a turn ends it, and a project remembers which
        linkreceive::AutoDelay::measured = 1; Host rx2(newReceive(), false); rx2.turn(Enable, 1);
        CHECK(run(25, [&] { rx2.block(); return !rx.text(Delay).starts_with("200"); })); run(.1, [&] { rx2.block(); return false; });
        printf("the delay set itself to %s, the other's %s\n", rx.text(Delay).c_str(), rx2.text(Delay).c_str());
        CHECK(rx.text(Suggested) == "Auto" && std::fabs(rx.knobs.at[Delay] - rx.value[Delay]) < 1e-9 && rx2.text(Delay) == rx.text(Delay));
        rx.turn(Delay, rx.value[Delay]); run(.1, nullptr); CHECK(rx.text(Suggested) == "Auto"); run(.6, nullptr);   // echoes
        auto itself = save(rx); rx.turn(Delay, .5); run(.1, nullptr); CHECK(rx.text(Suggested) != "Auto" && rx.value[Delay] == .5); run(2, nullptr); CHECK(rx.value[Delay] == .5);
        auto user = save(rx); const std::string s(user->getData(), size_t(user->getSize())); MemoryStream old(const_cast<char *>(s.data()), TSize(s.size() - 8));   // 0.9.0
        CHECK(rx.component->setState(itself) == kResultOk); run(.1, nullptr); CHECK(rx.text(Suggested) == "Auto");
        CHECK(rx.component->setState(&old) == kResultOk); rx.value[Delay] = .5; run(1, nullptr); CHECK(rx.text(Suggested) != "Auto" && rx.edit->getParamNormalized(Delay) == .5);
        rx.turn(Enable, 0); run(1, nullptr); rx.turn(Enable, 1); CHECK(run(10, [&] { return rx.text(RStatus) == "Receiving"; })); rx.knobs.edited.clear();
    }
    // a restored or echoed suggestion must not move the delay
    const double before = rx.value[Delay]; rx.turn(Suggested, .3); run(.1, nullptr); CHECK(rx.value[Delay] == before); CHECK(rx.text(Suggested) == "--");
    CHECK(run(20, [&] { return rx.text(Suggested) != "--"; }));
    run(1, nullptr); rx.turn(Suggested, rx.value[Suggested]); run(.1, nullptr); CHECK(rx.value[Delay] == before);
    printf("this computer ran up to %.0f ms late, a thread of normal priority up to %.0f ms\n", worst, held.load()); printf("suggested %s, delay %s, devices %s, tempo %s, lost %s, gaps %s, reserve %s, rate %s\n", rx.text(Suggested).c_str(), rx.text(Delay).c_str(), rx.text(RDevices).c_str(), rx.text(RTempo).c_str(), rx.text(Lost).c_str(), rx.text(Gaps).c_str(), rx.text(Reserve).c_str(), rx.text(Rate).c_str());
    CHECK(rx.text(RTempo) == "120.0" && rx.text(Rate) == "48k" && rx.text(RDevices) != "0" && rx.text(Reserve) != "--" && rx.text(LeftOut).ends_with(" ms"));
    // a turn takes the suggestion, and Delay sets itself from then on. The suggestion can change by itself at any time
    const std::string advised = rx.text(Suggested); rx.turn(Suggested, rx.value[Suggested] + .02); rx.block(); rx.block();
    CHECK(rx.text(Suggested) == "Auto"); CHECK(std::fabs(std::stod(rx.text(Delay)) - std::stod(advised)) <= 30);
    {   // Delay's knob goes on from the suggestion, all the way down
        auto edits = [&] { return std::count(rx.knobs.edited.begin(), rx.knobs.edited.end(), ParamID(Delay)); };
        const double taken = rx.value[Delay]; CHECK(edits() == 1 && rx.knobs.edited.size() == 1 && rx.knobs.open == 0); CHECK(std::fabs(rx.knobs.at[Delay] - taken) < 1e-9);
        run(.6, nullptr); rx.turn(Delay, 0); run(.1, nullptr); CHECK(rx.text(Delay).starts_with("20")); CHECK(edits() == 1);
        rx.turn(Suggested, rx.value[Suggested] + .02); run(.1, nullptr); CHECK(edits() == 2 && rx.value[Delay] > 0); run(.6, nullptr);
        const double from = rx.value[Delay]; rx.turnBy(Delay, -.02); CHECK(rx.value[Delay] < from && rx.value[Delay] > from - .021);
        rx.turnBy(Delay, -1); run(.1, nullptr); CHECK(rx.text(Delay).starts_with("20")); CHECK(edits() == 2);
        rx.turn(Suggested, rx.value[Suggested] + .02); run(.1, nullptr); CHECK(edits() == 3); run(.6, nullptr); rx.turn(Delay, .5); run(.1, nullptr);
    }
    printf("after a turn: suggested %s, delay %s\n", advised.c_str(), rx.text(Delay).c_str());
    {   // what the new readout says, and that the user can't set it
        const double keep = rx.value[LeftOut]; rx.value[LeftOut] = 0; CHECK(rx.text(LeftOut) == "0 ms"); rx.value[LeftOut] = 13. / 500; CHECK(rx.text(LeftOut) == "130 ms"); rx.value[LeftOut] = 1; CHECK(rx.text(LeftOut) == "5+ s");
        rx.value[LeftOut] = keep; rx.turn(LeftOut, .9); run(.1, nullptr); CHECK(rx.value[LeftOut] < .5);
    }
    {   // a state of 0.5.2, without Left Out: 14 entries of 12 bytes after the 12 of the head, then the channel's name
        rx.turn(Level, .6); run(.1, nullptr); auto now = save(rx); const std::string s(now->getData(), size_t(now->getSize())); CHECK(uint8_t(s[8]) == 22);
        std::string old = s.substr(0, 12 + 14 * 12) + s.substr(12 + 22 * 12); old[8] = 14; MemoryStream m(old.data(), TSize(old.size()));
        const double delay = rx.value[Delay]; rx.turn(Level, .1); rx.turn(Delay, .9); run(.1, nullptr); CHECK(rx.component->setState(&m) == kResultOk);
        CHECK(std::fabs(rx.edit->getParamNormalized(Level) - .6) < 1e-6 && std::fabs(rx.edit->getParamNormalized(Delay) - delay) < 1e-6);
        rx.value[Delay] = delay; rx.value[Level] = .6; run(.5, nullptr); CHECK(rx.text(Channel) == "Drums - Maschine+" && rx.text(Rate) == "48k");
    }
    {   // Catch, from the switch and from the pads
        auto loud = [&] { float top = 0; for (float x : rx.b[0]) top = std::max(top, std::fabs(x)); return top > .05f; };
        auto edits = [&] { return std::count(rx.knobs.edited.begin(), rx.knobs.edited.end(), ParamID(CatchOn)); };
        CHECK(rx.text(Length) == "4 bars" && rx.text(Pads) == "Catch" && rx.text(CatchOn) == "Off");
        rx.turn(Length, 0); CHECK(run(8, [&] { return rx.text(Loop) == "Ready"; })); CHECK(rx.text(Memory) != "0 s"); run(.5, nullptr);
        rx.turn(CatchOn, 1); run(.2, nullptr); CHECK(rx.text(Loop) == "1 bar" && loud()); CHECK(edits() == 0);
        rx.turn(CatchOn, 0); run(.2, nullptr); CHECK(rx.text(Loop) == "Ready");
        rx.note(60, true, 17); run(.1, nullptr); CHECK(rx.text(Loop) == "1 bar" && rx.text(CatchOn) == "On" && edits() == 1 && rx.knobs.at[CatchOn] == 1);
        rx.turn(CatchOn, 1); run(.1, nullptr); rx.turn(CatchOn, 0); run(.1, nullptr); CHECK(rx.text(Loop) == "1 bar" && rx.text(CatchOn) == "On");   // late echoes
        rx.note(60, false); run(.6, nullptr); rx.turn(Pads, 1); run(.1, nullptr); CHECK(rx.text(Pads) == "Slices");
        rx.note(64, true); run(.1, nullptr); CHECK(rx.text(Loop) == "Slice 5"); rx.note(64, false); run(.1, nullptr); CHECK(rx.text(Loop) == "1 bar");
        tx.turn(Enable, 0); run(3, nullptr); CHECK(loud() && rx.text(Loop) == "1 bar");   // the sender is gone, the loop goes on
        auto kept = save(rx); CHECK(rx.component->setState(kept) == kResultOk); run(.2, nullptr); CHECK(rx.text(Loop) != "1 bar" && !loud()); CHECK(rx.edit->getParamNormalized(CatchOn) == 0);
        rx.value[CatchOn] = 0; tx.turn(Enable, 1); CHECK(run(15, [&] { return rx.text(RStatus) == "Receiving" && loud(); }));
        rx.turn(Pads, 0); rx.note(60, true); run(.1, nullptr); CHECK(rx.text(CatchOn) == "On"); rx.turn(Enable, 0); run(.7, nullptr); CHECK(rx.text(CatchOn) == "Off" && rx.text(Loop) == "--" && !loud());
        rx.note(60, true); run(.1, nullptr); CHECK(rx.text(CatchOn) == "Off");   // off means off
        rx.turn(Enable, 1); CHECK(run(15, [&] { return rx.text(RStatus) == "Receiving"; }));
    }
    {   // Keep: the loop goes to the card for Drop, and the switch shows whether it is there
        Dl_info me; dladdr(reinterpret_cast<void *>(newReceive), &me); const std::string path = me.dli_fname, folder = path.substr(0, path.rfind("/VST/")) + "/Nightjar Drop/Kept loops";
        const auto loops = [&] { std::vector<std::filesystem::path> all; std::error_code e; for (auto &f : std::filesystem::directory_iterator(folder, e)) if (f.path().extension() == ".wav") all.push_back(f.path()); return all; };
        std::filesystem::remove_all(folder); CHECK(run(8, [&] { return rx.text(Loop) == "Ready"; }));
        CHECK(rx.text(Keep) == "Off" && rx.text(Kept) == "--"); rx.turn(Keep, 1); run(.1, nullptr); CHECK(rx.text(Keep) == "Off" && rx.knobs.at[Keep] == 0 && loops().empty());   // no loop yet
        run(.6, nullptr); rx.turn(CatchOn, 1); run(.3, nullptr); rx.turn(Keep, 1); CHECK(run(3, [&] { return rx.text(Kept) == "Saved"; })); CHECK(rx.text(Keep) == "On" && loops().size() == 1);
        CHECK(std::filesystem::exists(folder + "/New")); if (!loops().empty()) { CHECK(std::filesystem::file_size(loops()[0]) > 96000 * 4); std::ifstream f(loops()[0], std::ios::binary); const std::string all{std::istreambuf_iterator<char>(f), {}}; CHECK(all.find("INAM\6") != std::string::npos && all.find("Drums") != std::string::npos && all.find("Maschine+") != std::string::npos); }
        rx.turn(Keep, 0); run(.1, nullptr); CHECK(rx.text(Keep) == "On"); run(.6, nullptr); CHECK(loops().size() == 1);   // it is there, whatever the knob says
        rx.turn(CatchOn, 0); run(.2, nullptr); CHECK(rx.text(Keep) == "Off" && rx.text(Kept) == "--" && rx.knobs.at[Keep] == 0); run(.6, nullptr);
        std::filesystem::remove_all(folder); std::ofstream(folder) << "in the way"; rx.turn(CatchOn, 1); run(.3, nullptr); rx.turn(Keep, 1);
        CHECK(run(3, [&] { return rx.text(Kept) == "Can't write"; })); run(.1, nullptr); CHECK(rx.text(Keep) == "Off" && rx.text(CatchOn) == "On");
        std::filesystem::remove(folder); run(.6, nullptr); rx.turn(Keep, 1); CHECK(run(3, [&] { return rx.text(Kept) == "Saved"; })); CHECK(loops().size() == 1);   // and again
        rx.turn(CatchOn, 0); run(.7, nullptr);
    }
    // states: the new ones
    tx.turn(Level, .5); run(.1, nullptr); auto state = save(tx); tx2.component->setState(state); CHECK(std::fabs(tx2.edit->getParamNormalized(Level) - .5) < 1e-6);
    CHECK(std::fabs(tx2.edit->getParamNormalized(Name) - 1. / 19) < 1e-6);
    auto rs = save(rx); CHECK(rx.component->setState(rs) == kResultOk); run(.5, nullptr); CHECK(rx.value[Delay] == .5);
    CHECK(wrong == 0); printf("local sound: %ld of %ld blocks changed\n", wrong, 2 * k);
    tx.turn(Enable, 0); tx2.turn(Enable, 0); rx.turn(Enable, 0); run(1, nullptr); CHECK(tx.text(Status) == "Off" && rx.text(RStatus) == "Off" && rx.text(Suggested) == "--");
    printf("switched off: Send %s, Receive %s, suggested %s\n", tx.text(Status).c_str(), rx.text(RStatus).c_str(), rx.text(Suggested).c_str());
    over = true; plain.join();
    printf("forbidden calls in process(): %d\n", guardCount()); guardPrint(); CHECK(guardCount() == 0);
    puts(bad ? "plug-in test FAILED" : "plug-in test passed"); return bad;
}
