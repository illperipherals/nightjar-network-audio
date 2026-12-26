// SPDX-License-Identifier: GPL-2.0-or-later
// Nightjar Card Test: an effect that passes audio through and records every sound it is on to the
// card, through the stem recorder. log.txt beside the files says what the card and the host did.
#include "StemRecorder.h"

#include "dsp/Denormals.h"
#include "vst/ParamEffect.h"
#include "vst/State.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <array>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#include <dlfcn.h>
#include <pthread.h>
#include <sys/statvfs.h>
#include <unistd.h>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace cardtest {

const FUID kClassId(0x6E1F0C52, 0x93A24D7B, 0xB1C85E34, 0x7D20A9F6);

enum Param : ParamID { kRecord, kLoad, kStatus, kTime, kError, kSlowest, kNumParams };

using lab::vst::Display;
using lab::vst::Scale;
inline const std::array<lab::vst::ParamSpec, kNumParams> kParams = {{
    {STR16("Record"), STR16("Record"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Files per sound"), STR16("Files"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Status"), STR16("Status"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Seconds"), STR16("Seconds"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Error"), STR16("Error"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Slowest write"), STR16("Slowest"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
}};
constexpr std::array<const char *, 7> kStatuses = {"Ready", "Recording", "Saving", "Saved", "No card", "Can't write", "Card full"};
constexpr std::array<int, 4> kCopies = {1, 4, 8, 16};

int64_t nanos() { return std::chrono::steady_clock::now().time_since_epoch().count(); }

/// What the host said about a block, and when
struct Seen { int64_t mono, project, continuous, system; uint32_t state; int32_t frames; uint64_t thread; };

struct Probe
{
    int number = 0;
    std::array<Seen, 400> first{};             // blocks of the take
    std::atomic<uint32_t> count{0}, blocks{0};
    std::atomic<uint32_t> jumps{0};            // the position in use didn't go on by the block's length
    std::atomic<int64_t> longestGap{0};        // ns between two blocks
    // Audio thread
    int64_t lastMono = 0, expected = 0;
};

/// The folder "Native Instruments" of the card: the plug-in runs from <card>/Native Instruments/VST.
std::string cardFolder()
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&cardFolder), &info) || !info.dli_fname)
        return {};
    const std::string path = info.dli_fname;
    const auto at = path.rfind("/VST/");
    return at == std::string::npos ? std::string() : path.substr(0, at);
}

std::string pluginPath()
{
    Dl_info info{};
    return dladdr(reinterpret_cast<void *>(&cardFolder), &info) && info.dli_fname ? info.dli_fname : "?";
}

/// What all instances share
struct Shared
{
    Shared() : recorder(options()) {}

    linksend::StemRecorder::Options options()
    {
        linksend::StemRecorder::Options o;
        if (const std::string card = cardFolder(); !card.empty())
            o.folder = card + "/Nightjar Stems";
        o.finished = [this](const linksend::StemRecorder::Figures &f) { log(f); };
        return o;
    }

    void log(const linksend::StemRecorder::Figures &f)
    {
        slowest.store(static_cast<int>(std::max(f.worstWriteMs, f.worstSyncMs)));
        std::string text;
        char line[400];
        const auto say = [&](const char *format, auto... values) {
            snprintf(line, sizeof(line), format, values...);
            text += line;
            fprintf(stderr, "NightjarCardTest: %s", line);
        };
        say("plug-in %s\n", pluginPath().c_str());
        say("user %d, take \"%s\", error %d %s\n", static_cast<int>(getuid()), f.folder.c_str(), f.error, strerror(f.error));
        say("files %d, seconds %.3f, bytes %llu, dropped frames %llu\n", f.files, f.seconds,
            static_cast<unsigned long long>(f.bytes), static_cast<unsigned long long>(f.dropped));
        say("slowest write %.1f ms, slowest sync %.1f ms, fullest queue %.1f %%\n", f.worstWriteMs, f.worstSyncMs,
            100.0 * f.fullestQueue);
        struct statvfs space{};
        if (statvfs(cardFolder().c_str(), &space) == 0)
            say("free %.2f GB of %.2f GB\n", 1e-9 * static_cast<double>(space.f_bavail) * static_cast<double>(space.f_frsize),
                1e-9 * static_cast<double>(space.f_blocks) * static_cast<double>(space.f_frsize));
        std::ifstream mounts("/proc/mounts");
        for (std::string mount; std::getline(mounts, mount);)
            if (mount.find("/run/media") != std::string::npos || mount.find("mmcblk") != std::string::npos)
                say("mount %s\n", mount.c_str());
        std::lock_guard<std::mutex> lock(mutex);
        for (const Probe *p : probes) {
            say("sound %d: blocks %u, jumps %u, longest gap %.2f ms\n", p->number, p->blocks.load(), p->jumps.load(),
                1e-6 * static_cast<double>(p->longestGap.load()));
        }
        text += "sound,mono_ns,project,continuous,system_ns,state,frames,thread\n";
        for (const Probe *p : probes)
            for (uint32_t i = 0; i < std::min<uint32_t>(p->count.load(std::memory_order_acquire), static_cast<uint32_t>(p->first.size())); ++i) {
                const Seen &s = p->first[i];
                snprintf(line, sizeof(line), "%d,%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",0x%x,%d,%llx\n", p->number,
                         s.mono, s.project, s.continuous, s.system, s.state, s.frames, static_cast<unsigned long long>(s.thread));
                text += line;
            }
        if (!f.folder.empty())
            std::ofstream(f.folder + "/log.txt") << text;
    }

    std::mutex mutex;
    std::vector<Probe *> probes;   // with the mutex held
    int last = 0;
    std::atomic<int> slowest{0};
    std::atomic<int64_t> anchor{0};   // mono time of position 0, for a host without a continuous clock
    linksend::StemRecorder recorder;   // last: its thread ends first
};

// Never destroyed as statics: a plug-in that is unloaded must not leave work for the end of the process.
std::mutex &gate() { static auto *m = new std::mutex; return *m; }
std::weak_ptr<Shared> &current() { static auto *w = new std::weak_ptr<Shared>; return *w; }

class Plugin : public lab::vst::ParamEffect
{
public:
    Plugin() : ParamEffect(kParams, lab::vst::stateMagic('M', 'P', 'C', 'T'), 1) {}
    static FUnknown *createInstance(void *) { return static_cast<IAudioProcessor *>(new Plugin); }

    tresult PLUGIN_API initialize(FUnknown *context) override
    {
        const tresult result = ParamEffect::initialize(context);
        if (result != kResultOk)
            return result;
        for (ParamID id = 0; id < kNumParams; ++id)
            parameters.getParameter(id)->getInfo().stepCount = steps(id);
        addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        leave();
        return ParamEffect::terminate();
    }

    tresult PLUGIN_API setActive(TBool state) override
    {
        if (state && !shared_) {
            std::lock_guard<std::mutex> lock(gate());
            shared_ = current().lock();
            if (!shared_)
                current() = shared_ = std::make_shared<Shared>();
            shared_->recorder.setRate(processSetup.sampleRate);
            {
                std::lock_guard<std::mutex> inner(shared_->mutex);
                probe_.number = ++shared_->last;
                shared_->probes.push_back(&probe_);
            }
            name_ = "Sound " + std::to_string(probe_.number);
            track_ = shared_->recorder.add(name_.c_str());
        }
        return ParamEffect::setActive(state);
    }

    tresult PLUGIN_API setState(IBStream *stream) override
    {
        const tresult result = ParamEffect::setState(stream);
        setNormalized(kRecord, 0.0);   // a project must never start to record by itself
        return result;
    }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement *in, int32 numIns, SpeakerArrangement *out, int32 numOuts) override
    {
        if (numIns == 1 && numOuts == 1 && in[0] == SpeakerArr::kStereo && out[0] == SpeakerArr::kStereo)
            return ParamEffect::setBusArrangements(in, 1, out, 1);
        return kResultFalse;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override { return size == kSample32 ? kResultTrue : kResultFalse; }

    tresult PLUGIN_API getParamStringByValue(ParamID id, ParamValue value, String128 string) override
    {
        if (id >= kNumParams)
            return kResultFalse;
        const int step = stepOf(value, steps(id));
        std::string text;
        switch (id) {
        case kRecord: text = step ? "On" : "Off"; break;
        case kLoad: text = std::to_string(kCopies[static_cast<size_t>(step)]); break;
        case kStatus: text = kStatuses[static_cast<size_t>(step)]; break;
        case kSlowest: text = std::to_string(step) + " ms"; break;
        default: text = std::to_string(step);
        }
        UString(string, 128).fromAscii(text.c_str());
        return kResultOk;
    }

    tresult PLUGIN_API getParamValueByString(ParamID id, TChar *string, ParamValue &value) override
    {
        if (id >= kNumParams || !string)
            return kResultFalse;
        String128 text;
        for (int i = 0; i <= steps(id); ++i) {
            getParamStringByValue(id, static_cast<double>(i) / steps(id), text);
            if (!tstrcmp(text, string)) {
                value = static_cast<double>(i) / steps(id);
                return kResultOk;
            }
        }
        return kResultFalse;
    }

    tresult PLUGIN_API process(ProcessData &data) override
    {
        const lab::dsp::ScopedFlushDenormals flushDenormals;
        applyParameterChanges(data.inputParameterChanges);
        if (shared_) {
            auto &recorder = shared_->recorder;
            // Any sound's knob starts and ends the take of all
            if (const bool on = normalized(kRecord) >= 0.5; on != on_) {
                on_ = on;
                if (on)
                    recorder.setCopies(kCopies[static_cast<size_t>(stepOf(normalized(kLoad), steps(kLoad)))]);
                recorder.request(on);
            }
            show(data.outputParameterChanges, kStatus, static_cast<int>(recorder.status()));
            show(data.outputParameterChanges, kTime, recorder.seconds());
            show(data.outputParameterChanges, kError, recorder.error());
            show(data.outputParameterChanges, kSlowest, shared_->slowest.load(std::memory_order_relaxed));
        }
        if (data.numSamples <= 0 || data.numOutputs < 1 || data.outputs[0].numChannels < 2)
            return kResultOk;
        const size_t bytes = static_cast<size_t>(data.numSamples) * sizeof(float);
        float **out = data.outputs[0].channelBuffers32;
        if (data.numInputs < 1 || data.inputs[0].numChannels < 2) {
            memset(out[0], 0, bytes);
            memset(out[1], 0, bytes);
            data.outputs[0].silenceFlags = 3;
        } else {
            float **in = data.inputs[0].channelBuffers32;
            for (int c = 0; c < 2; ++c)
                if (out[c] != in[c])
                    memmove(out[c], in[c], bytes);
            data.outputs[0].silenceFlags = data.inputs[0].silenceFlags;
        }
        if (track_)
            track_->push(out[0], out[1], data.numSamples, note(data), 1.0f);
        return kResultOk;
    }

private:
    static int steps(ParamID id)
    {
        switch (id) {
        case kRecord: return 1;
        case kLoad: return static_cast<int>(kCopies.size()) - 1;
        case kStatus: return static_cast<int>(kStatuses.size()) - 1;
        case kError: return 150;
        default: return 5000;
        }
    }
    static int stepOf(double value, int count) { return std::min(count, static_cast<int>(value * (count + 1))); }

    void show(IParameterChanges *changes, ParamID id, int step)
    {
        step = std::clamp(step, 0, steps(id));
        int32 index = 0;
        if (!changes || shown_[id] == step)
            return;
        if (auto *queue = changes->addParameterData(id, index);
            queue && queue->addPoint(0, static_cast<double>(step) / steps(id), index) == kResultOk)
            shown_[id] = step;
    }

    /// Notes what the host says, and returns the block's position.
    int64_t note(const ProcessData &data)
    {
        Seen s{nanos(), 0, 0, 0, 0, data.numSamples, static_cast<uint64_t>(pthread_self())};
        if (const ProcessContext *c = data.processContext)
            s = {s.mono, c->projectTimeSamples, c->continousTimeSamples, c->systemTime, c->state, s.frames, s.thread};
        int64_t position = s.continuous;
        if (!(s.state & ProcessContext::kContTimeValid)) {
            // No clock from the host: count from the first block, which is good to a block or so
            if (probe_.blocks.load(std::memory_order_relaxed) == 0) {
                int64_t none = 0;
                shared_->anchor.compare_exchange_strong(none, s.mono);
                position = static_cast<int64_t>(1e-9 * static_cast<double>(s.mono - shared_->anchor.load()) * processSetup.sampleRate);
            } else {
                position = probe_.expected;
            }
        }
        const bool recording = shared_->recorder.status() == linksend::StemStatus::Recording;
        if (recording && !wasRecording_) {
            probe_.count.store(0, std::memory_order_relaxed);
            probe_.jumps.store(0, std::memory_order_relaxed);
            probe_.longestGap.store(0, std::memory_order_relaxed);
        }
        wasRecording_ = recording;
        if (probe_.blocks.fetch_add(1, std::memory_order_relaxed) > 0) {
            if (position != probe_.expected)
                probe_.jumps.fetch_add(1, std::memory_order_relaxed);
            if (s.mono - probe_.lastMono > probe_.longestGap.load(std::memory_order_relaxed))
                probe_.longestGap.store(s.mono - probe_.lastMono, std::memory_order_relaxed);
        }
        if (const uint32_t n = probe_.count.load(std::memory_order_relaxed); recording && n < probe_.first.size()) {
            probe_.first[n] = s;
            probe_.count.store(n + 1, std::memory_order_release);
        }
        probe_.lastMono = s.mono;
        probe_.expected = position + data.numSamples;
        return position;
    }

    void leave()
    {
        if (!shared_)
            return;
        shared_->recorder.remove(track_);
        {
            std::lock_guard<std::mutex> inner(shared_->mutex);
            std::erase(shared_->probes, &probe_);
        }
        track_.reset();
        std::lock_guard<std::mutex> lock(gate());   // the last one ends the recorder: none may start meanwhile
        shared_.reset();
    }

    std::shared_ptr<Shared> shared_;
    std::shared_ptr<linksend::StemTrack> track_;
    Probe probe_;
    std::string name_;
    bool on_ = false, wasRecording_ = false;
    std::array<int, kNumParams> shown_ = [] { std::array<int, kNumParams> a; a.fill(-1); return a; }();
};

} // namespace cardtest

BEGIN_FACTORY_DEF("Nightjar Solutions", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(cardtest::kClassId), PClassInfo::kManyInstances, kVstAudioEffectClass, "Nightjar Card Test", 0,
           "Fx|Tools", LAB_PLUGIN_VERSION, kVstVersionString, cardtest::Plugin::createInstance)
END_FACTORY
