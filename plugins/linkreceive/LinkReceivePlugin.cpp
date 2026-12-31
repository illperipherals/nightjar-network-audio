// SPDX-License-Identifier: GPL-2.0-or-later
// Nightjar Receive: an instrument that plays one Link Audio channel from the network.
// It never changes the session's tempo or transport. Based on the structure of NI's Zacken example.
#include "AutoDelay.h"
#include "LinkReceiver.h"
#include "../linkshared/Card.h"
#include "../linkshared/Readouts.h"

#include "dsp/Denormals.h"
#include "vst/ParamEffect.h"
#include "vst/State.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace linkreceive {

const FUID kClassId(0x9E1D6A27, 0x53C84B0F, 0x8F42D7A6, 0x1B7CE530);

// Append only. The second page of eight has the details, the third is Catch.
enum Param : ParamID { kEnable, kLevel, kChannel, kDelay, kAlign, kStatus, kSuggested, kSignal,
                       kDevices, kTempo, kLost, kGaps, kReserve, kRate, kLeftOut, kMemory,
                       kCatch, kLength, kPads, kLoop, kKeep, kKept, kNumParams };

using lab::vst::Display;
using lab::vst::Scale;
inline const std::array<lab::vst::ParamSpec, kNumParams> kParams = {{
    {STR16("Enable"), STR16("Enable"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Level"), STR16("Level"), STR16("dB"), Scale::Squared, Display::Decibels, 0.0, 1.0, 1.0},
    {STR16("Channel"), STR16("Channel"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Delay"), STR16("Delay"), STR16("ms"), Scale::Exponential, Display::Milliseconds, 20.0, 2000.0, 200.0},
    {STR16("Align"), STR16("Align"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Status"), STR16("Status"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Suggested Delay"), STR16("Suggest"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Signal"), STR16("Signal"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Devices"), STR16("Devices"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Link Tempo"), STR16("Tempo"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Lost"), STR16("Lost"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Gaps"), STR16("Gaps"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Reserve"), STR16("Reserve"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Stream Rate"), STR16("Rate"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Left Out"), STR16("Left Out"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Memory"), STR16("Memory"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Catch"), STR16("Catch"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Length"), STR16("Length"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 2.0 / 3.0},
    {STR16("Pads"), STR16("Pads"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Loop"), STR16("Loop"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Keep"), STR16("Keep"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Kept"), STR16("Kept"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
}};

constexpr std::array<const char *, 2> kOffOn = {"Off", "On"};
constexpr std::array<const char *, 3> kAligns = {"Time", "Beat", "Bar"};
constexpr std::array<const char *, 7> kStatuses = {"Off",  "Searching", "Connecting",   "Receiving",
                                                     "Gaps", "In use",    "Tempo differs"};
constexpr std::array<const char *, 4> kSignals = {"None", "Low", "Good", "Clipping"};
constexpr std::array<const char *, 6> kRates = {"--", "44.1k", "48k", "88.2k", "96k", "Other"};
constexpr std::array<const char *, 4> kLengths = {"1 bar", "2 bars", "4 bars", "8 bars"};
constexpr std::array<const char *, 2> kPadModes = {"Catch", "Slices"};
constexpr std::array<const char *, 3> kLoopStates = {"--", "Filling", "Ready"};   // then the lengths, then the slices
constexpr std::array<const char *, 6> kKeepStates = {"--", "Saving", "Saved", "No card", "Can't write", "Card full"};
constexpr int kMostSeconds = 30;   // more than Memory ever holds: 24 s at 44.1 kHz
constexpr int kFirstPad = 60;      // the note of slice 1
constexpr int kReserveStep = 10;   // ms
constexpr int kAutoStep = linkshared::DelayAdvisor::kMax / linkshared::DelayAdvisor::kStep + 1;   // Suggested Delay says "Auto"
constexpr int kLeftOutStep = 10, kMostLeftOut = 5000;   // ms
constexpr uint32_t kNameMagic = lab::vst::stateMagic('N', 'A', 'M', 'E');
constexpr uint32_t kAutoMagic = lab::vst::stateMagic('A', 'U', 'T', 'O');
constexpr uint32_t kMaxName = 256;

int stepOf(double value, int steps) { return std::min(steps, static_cast<int>(value * (steps + 1))); }

int rateStep(int rate)
{
    return rate == 0 ? 0 : rate == 44100 ? 1 : rate == 48000 ? 2 : rate == 88200 ? 3 : rate == 96000 ? 4 : 5;
}

/// A switch that the user turns, and that also moves by itself. Audio thread. Maschine sends back late what it was
/// told, so for a moment after the switch moved by itself what comes is no turn.
struct Switch
{
    explicit Switch(ParamID param) : id(param) {}

    /// Whether the user turned it to `wanted`.
    bool turned(bool wanted, int frames)
    {
        const bool now = wanted != shown && quiet <= 0;
        if (now)
            shown = wanted;
        quiet = std::max(0, quiet - frames);
        return now;
    }
    /// How it really stands. Returns whether `wanted` has to be put right.
    bool settle(bool truth, bool wanted, double rate)
    {
        if (truth == shown && wanted == shown)
            return false;
        if (truth != shown)
            quiet = static_cast<int>(rate / 2);
        shown = truth;
        return untold = true;
    }
    /// It stands as a project was saved: nobody turned it.
    void adopt(bool wanted)
    {
        shown = wanted;
        untold = false;
        quiet = 0;
    }
    void tell(IParameterChanges *changes)   // a host may leave the list out of a block
    {
        const double value = shown ? 1.0 : 0.0;
        if (untold && changes && linkshared::Readout::tell(changes, id, value)) {
            untold = false;
            taken.store(value);
        }
    }

    static constexpr double kNone = -1.0;
    const ParamID id;
    bool shown = false;    // how the switch stands
    bool untold = false;   // the host doesn't know it yet
    int quiet = 0;         // for how many frames its echoes may still come
    std::atomic<double> taken{kNone};   // until the host's knob has it
};

class Plugin : public lab::vst::ParamEffect, public IAudioPresentationLatency
{
public:
    Plugin() : ParamEffect(kParams, lab::vst::stateMagic('M', 'P', 'L', 'R'), 1) {}

    static FUnknown *createInstance(void *) { return static_cast<IAudioProcessor *>(new Plugin); }

    tresult PLUGIN_API initialize(FUnknown *context) override
    {
        const tresult result = ParamEffect::initialize(context);
        if (result != kResultOk)
            return result;
        for (ParamID id : {kEnable, kChannel, kAlign, kStatus, kSuggested, kSignal, kDevices, kLost, kGaps, kReserve, kRate, kLeftOut,
                           kMemory, kCatch, kLength, kPads, kLoop, kKeep, kKept})
            parameters.getParameter(id)->getInfo().stepCount = steps(id);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        addEventInput(STR16("Event In"), 1);   // makes it an instrument; notes catch a loop and play its slices
        receiver_.setLoopFolder(linkshared::besideVst("Nightjar Drop/Kept loops"));
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        receiver_.stop();
        return ParamEffect::terminate();
    }

    tresult PLUGIN_API getParamStringByValue(ParamID id, ParamValue value, String128 string) override
    {
        const int count = steps(id);
        if (count == 0)
            return ParamEffect::getParamStringByValue(id, value, string);
        UString(string, 128).fromAscii(textOf(id, stepOf(value, count)).c_str());
        return kResultOk;
    }

    tresult PLUGIN_API getParamValueByString(ParamID id, TChar *string, ParamValue &value) override
    {
        const int count = steps(id);
        if (count == 0)
            return ParamEffect::getParamValueByString(id, string, value);
        if (!string)
            return kResultFalse;
        char text[128];
        UString(string, 128).toAscii(text, sizeof(text));
        for (int i = 0; i <= count; ++i)
            if (textOf(id, i) == text) {
                value = static_cast<double>(i) / count;
                return kResultOk;
            }
        return kResultFalse;
    }

    // Host's UI thread: it brings what process() told it, and what the user turned.
    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue value) override
    {
        const tresult result = ParamEffect::setParamNormalized(id, value);
        handOver(kDelay, takenDelay_);
        for (Switch *s : {&enable_, &catch_, &keep_})
            handOver(s->id, s->taken);
        return result;
    }

    // The state is the common one, then the name of the chosen channel, then whether Delay sets itself. A reader of
    // the common part alone stops before the name, and a state without the rest only lacks that: up to 0.9.0 the
    // Delay was the user's own.
    tresult PLUGIN_API getState(IBStream *stream) override
    {
        if (const tresult result = ParamEffect::getState(stream); result != kResultOk)
            return result;
        const ChannelName name = receiver_.pinned();
        return writeInt(stream, kNameMagic) && writeText(stream, name.peer) && writeText(stream, name.channel)
                       && writeInt(stream, kAutoMagic) && writeInt(stream, auto_.load() ? 1 : 0)
                   ? kResultOk
                   : kResultFalse;
    }

    tresult PLUGIN_API setState(IBStream *stream) override
    {
        takenDelay_.store(kNone);   // the state brings a Delay of its own, and Enable
        enable_.taken.store(kNone);
        const bool automatic = auto_.exchange(false);   // or it could change the Delay that comes
        if (const tresult result = ParamEffect::setState(stream); result != kResultOk) {
            auto_.store(automatic);
            return result;
        }
        for (Switch *s : {&catch_, &keep_}) {   // the audio of a loop isn't saved
            s->taken.store(kNone);
            setNormalized(s->id, 0.0);
            ParamEffect::setParamNormalized(s->id, 0.0);
        }
        ChannelName name;
        uint32_t magic = 0;
        if (!readInt(stream, magic) || magic != kNameMagic || !readText(stream, name.peer)
            || !readText(stream, name.channel))
            name = {};
        uint32_t itself = 0;
        auto_.store(readInt(stream, magic) && magic == kAutoMagic && readInt(stream, itself) && itself == 1);
        const int slot = stepOf(normalized(kChannel), steps(kChannel));
        receiver_.setSlot(slot);   // first, or the worker could drop the name with the old slot
        receiver_.pin(slot, name);
        for (auto *readout : {&status_, &suggested_, &signal_, &devices_, &tempo_, &lost_, &gaps_, &reserve_, &rate_, &leftOut_,
                              &memory_, &loop_, &kept_})
            readout->resend();   // the state put back what they showed when it was saved
        for (ParamID id : {kEnable, kDelay})   // the audio thread may have changed them meanwhile
            setNormalized(id, getParamNormalized(id));
        loaded_.store(true);
        return kResultOk;
    }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement *, int32 numIns, SpeakerArrangement *out,
                                          int32 numOuts) override
    {
        if (numIns == 0 && numOuts == 1 && out[0] == SpeakerArr::kStereo)
            return ParamEffect::setBusArrangements(nullptr, 0, out, 1);
        return kResultFalse;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override
    {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API setupProcessing(ProcessSetup &setup) override
    {
        receiver_.setFormat(setup.sampleRate);
        return ParamEffect::setupProcessing(setup);
    }

    tresult PLUGIN_API setActive(TBool state) override
    {
        if (state)
            receiver_.start();
        else
            autoDelay_.leave();
        return ParamEffect::setActive(state);
    }

    tresult PLUGIN_API setAudioPresentationLatencySamples(BusDirection dir, int32 bus, uint32 latency) override
    {
        if (dir == kOutput && bus == 0)
            receiver_.setLatencySamples(latency);
        return kResultOk;
    }

    tresult PLUGIN_API process(ProcessData &data) override
    {
        const lab::dsp::ScopedFlushDenormals flushDenormals;
        applyParameterChanges(data.inputParameterChanges);
        if (const double taken = takenDelay_.load(); taken != kNone && std::fabs(normalized(kDelay) - taken) > 1e-4)
            takenDelay_.store(kNone);   // the user has turned Delay since
        updateEnable(data);
        receiver_.setSlot(slot_);
        receiver_.setEnabled(normalized(kEnable) >= 0.5);
        if (const ProcessContext *c = data.processContext; c && (c->state & ProcessContext::kTempoValid))
            receiver_.setHostTempo(c->tempo);
        status_.send(static_cast<int>(receiver_.status()), data.inputParameterChanges, data.outputParameterChanges);
        updateDelay(data);
        devices_.send(receiver_.peers(), data.inputParameterChanges, data.outputParameterChanges);
        tempo_.send(linkshared::tempoStep(receiver_.sessionTempo()), data.inputParameterChanges, data.outputParameterChanges);
        lost_.send(receiver_.lost(), data.inputParameterChanges, data.outputParameterChanges);
        gaps_.send(receiver_.gaps(), data.inputParameterChanges, data.outputParameterChanges);
        reserve_.send(receiver_.reserve() < 0 ? 0 : 1 + receiver_.reserve() / kReserveStep, data.inputParameterChanges, data.outputParameterChanges);
        rate_.send(rateStep(receiver_.streamRate()), data.inputParameterChanges, data.outputParameterChanges);
        leftOut_.send(receiver_.leftOut() / kLeftOutStep, data.inputParameterChanges, data.outputParameterChanges);
        if (data.numSamples <= 0 || data.numOutputs < 1 || data.outputs[0].numChannels < 2)
            return kResultOk;

        float *left = data.outputs[0].channelBuffers32[0], *right = data.outputs[0].channelBuffers32[1];
        const bool heard = receiver_.process(left, right, data.numSamples, plain(kDelay) / 1000.0,
                                             static_cast<Align>(stepOf(normalized(kAlign), steps(kAlign))));
        // Before Level: silence here means that silence arrives.
        const auto signal = watch_.update(left, right, data.numSamples, 1.0f, processSetup.sampleRate);
        signal_.send(static_cast<int>(signal), data.inputParameterChanges, data.outputParameterChanges);
        const bool sounded = perform(data, left, right, heard);
        const float target = static_cast<float>(plain(kLevel));
        const float slope = (target - gain_) / static_cast<float>(data.numSamples);
        for (int32 i = 0; i < data.numSamples; ++i) {
            gain_ += slope;
            left[i] *= gain_;
            right[i] *= gain_;
        }
        gain_ = target;
        data.outputs[0].silenceFlags = sounded ? 0 : 3;
        return kResultOk;
    }

    OBJ_METHODS(Plugin, ParamEffect)
    DEFINE_INTERFACES
        DEF_INTERFACE(IAudioPresentationLatency)
    END_DEFINE_INTERFACES(ParamEffect)
    REFCOUNT_METHODS(ParamEffect)

private:
    static bool changed(const ProcessData &data, ParamID id)
    {
        for (int32 i = 0, n = data.inputParameterChanges ? data.inputParameterChanges->getParameterCount() : 0; i < n; ++i)
            if (auto *queue = data.inputParameterChanges->getParameterData(i); queue && queue->getParameterId() == id)
                return true;
        return false;
    }

    // Audio thread. Choosing a channel switches Receive on. A project that brings another channel doesn't, nor a host
    // that sends the channel first of all, or again.
    void updateEnable(ProcessData &data)
    {
        const bool wanted = normalized(kEnable) >= 0.5;
        const int slot = stepOf(normalized(kChannel), steps(kChannel));
        const bool loaded = loaded_.exchange(false);
        if (loaded) {
            enable_.adopt(wanted);
            autoDelay_.leave();
            delay_ = kNone;
        }
        enable_.turned(wanted, data.numSamples);
        const bool chosen = !loaded && slot_ >= 0 && slot != slot_ && changed(data, kChannel) && !changed(data, kEnable);
        slot_ = slot;
        const bool on = enable_.shown || chosen;
        if (enable_.settle(on, wanted, processSetup.sampleRate))
            setNormalized(kEnable, on ? 1.0 : 0.0);
        enable_.tell(data.outputParameterChanges);
    }

    // Audio thread. Delay sets itself until the user turns it, and again once they turn the suggestion.
    void updateDelay(ProcessData &data)
    {
        const double now = normalized(kDelay);
        if (delay_ != kNone && std::fabs(now - delay_) > 1e-4 && quietDelay_ <= 0 && changed(data, kDelay))
            auto_.store(false);
        quietDelay_ = std::max(0, quietDelay_ - data.numSamples);   // what a host sends back late is no turn

        const bool on = normalized(kEnable) >= 0.5;
        const int advice = receiver_.suggestedDelay();
        const int shown = on && auto_.load() ? kAutoStep : advice / linkshared::DelayAdvisor::kStep;
        const bool asked = suggested_.send(shown, data.inputParameterChanges, data.outputParameterChanges);
        int to = 0;
        if (on && asked && advice > 0) {
            auto_.store(true);
            to = autoDelay_.take(advice);
        } else if (on && auto_.load()) {
            to = autoDelay_.update(data.numSamples / processSetup.sampleRate, advice, plain(kDelay),
                                   receiver_.status() == Status::Gaps);
        } else {
            autoDelay_.leave();
        }
        if (to > 0) {
            const double value = lab::vst::toNormalized(kParams[kDelay], to);
            setNormalized(kDelay, value);
            untoldDelay_ = true;
            quietDelay_ = static_cast<int>(processSetup.sampleRate / 2);
            takenDelay_.store(value);
        }
        delay_ = normalized(kDelay);
        if (untoldDelay_ && data.outputParameterChanges   // a host may leave the list out of a block
            && linkshared::Readout::tell(data.outputParameterChanges, kDelay, delay_))
            untoldDelay_ = false;
    }

    // Maschine shows a value that comes out of process(), but its knob goes on from the one it had. Only
    // an edit moves the knob too, and that is for the UI thread.
    void handOver(ParamID id, std::atomic<double> &taken)
    {
        const double value = taken.exchange(kNone);   // first: the host may call back from within the edit
        if (value == kNone)
            return;
        ParamEffect::setParamNormalized(id, value);
        beginEdit(id);
        performEdit(id, value);
        endEdit(id);
    }

    // Audio thread. The Catch switch and the pads both work the loop, and the switch shows how it stands. Keep stays on
    // while the loop that plays is saved, or is about to be.
    bool perform(ProcessData &data, float *left, float *right, bool heard)
    {
        std::array<Catch::Event, 64> events;
        int count = 0;
        const bool wanted = normalized(kCatch) >= 0.5;
        if (catch_.turned(wanted, data.numSamples))
            events[static_cast<size_t>(count++)] = {0, wanted ? Catch::Kind::Take : Catch::Kind::Release};
        const bool keep = normalized(kKeep) >= 0.5;
        if (keep_.turned(keep, data.numSamples) && keep)
            events[static_cast<size_t>(count++)] = {0, Catch::Kind::Keep};
        const bool slices = normalized(kPads) >= 0.5;
        for (int32 i = 0, n = data.inputEvents ? data.inputEvents->getEventCount() : 0; i < n && count < 64; ++i) {
            Event e{};
            if (data.inputEvents->getEvent(i, e) != kResultOk)
                continue;
            const int at = std::clamp<int>(e.sampleOffset, 0, data.numSamples - 1);
            if (e.type == Event::kNoteOnEvent && e.noteOn.velocity > 0.0f) {
                const int note = e.noteOn.pitch;
                events[static_cast<size_t>(count++)] = {at, slices ? Catch::Kind::Slice : Catch::Kind::Toggle,
                                                        ((note - kFirstPad) % Catch::kSlices + Catch::kSlices) % Catch::kSlices, note};
            } else if (e.type == Event::kNoteOffEvent || e.type == Event::kNoteOnEvent) {
                events[static_cast<size_t>(count++)] = {
                    at, Catch::Kind::Lift, 0, e.type == Event::kNoteOffEvent ? e.noteOff.pitch : e.noteOn.pitch};
            }
        }
        const int length = stepOf(normalized(kLength), steps(kLength));
        const bool sounded = receiver_.perform(left, right, data.numSamples, 1 << length, heard, events.data(), count);

        const Catch *memory = receiver_.caught();
        const bool caught = memory && memory->caught();
        if (catch_.settle(caught, wanted, processSetup.sampleRate))   // a pad, a take that found too little, or an echo
            setNormalized(kCatch, caught ? 1.0 : 0.0);
        catch_.tell(data.outputParameterChanges);
        const KeepStatus status = receiver_.keepStatus();
        const bool kept = status == KeepStatus::Saving || status == KeepStatus::Saved;
        if (keep_.settle(kept, keep, processSetup.sampleRate))
            setNormalized(kKeep, kept ? 1.0 : 0.0);
        keep_.tell(data.outputParameterChanges);
        kept_.send(static_cast<int>(status), data.inputParameterChanges, data.outputParameterChanges);
        const bool on = memory && normalized(kEnable) >= 0.5;
        memory_.send(on ? static_cast<int>(memory->seconds()) : 0, data.inputParameterChanges, data.outputParameterChanges);
        int state = !on ? 0 : memory->ready() ? 2 : 1;
        if (on && caught)
            state = memory->slice() >= 0 ? 7 + memory->slice()
                                         : 3 + static_cast<int>(std::lround(std::log2(std::max(1, memory->bars()))));
        loop_.send(state, data.inputParameterChanges, data.outputParameterChanges);
        return sounded;
    }

    static int steps(ParamID id)
    {
        switch (id) {
        case kEnable: return 1;
        case kChannel: return LinkReceiver::kSlots;
        case kAlign: return 2;
        case kStatus: return static_cast<int>(kStatuses.size()) - 1;
        case kSuggested: return kAutoStep;
        case kSignal: return static_cast<int>(kSignals.size()) - 1;
        case kDevices: return linkshared::kMostDevices;
        case kTempo: return linkshared::kTempoSteps;
        case kLost: return linkshared::kMostCounted;
        case kGaps: return linkshared::kMostCounted;
        case kReserve: return 201;   // none, then 0 to 2000 ms
        case kRate: return static_cast<int>(kRates.size()) - 1;
        case kLeftOut: return kMostLeftOut / kLeftOutStep;
        case kMemory: return kMostSeconds;
        case kCatch: return 1;
        case kLength: return static_cast<int>(kLengths.size()) - 1;
        case kPads: return 1;
        case kKeep: return 1;
        case kKept: return static_cast<int>(kKeepStates.size()) - 1;
        case kLoop: return static_cast<int>(kLoopStates.size() + kLengths.size()) + Catch::kSlices - 1;
        default: return 0;
        }
    }

    std::string textOf(ParamID id, int step) const
    {
        if (id == kChannel)
            return receiver_.slotText(step);
        if (id == kStatus)
            return kStatuses[static_cast<size_t>(step)];
        if (id == kSuggested)
            return step == 0 ? "--" : step == kAutoStep ? "Auto" : std::to_string(step * linkshared::DelayAdvisor::kStep) + " ms";
        if (id == kDevices)
            return std::to_string(step);
        if (id == kTempo)
            return linkshared::tempoText(step);
        if (id == kLost || id == kGaps)
            return linkshared::countText(step);
        if (id == kReserve)
            return step == 0 ? "--" : std::to_string((step - 1) * kReserveStep) + " ms";
        if (id == kLeftOut)
            return step * kLeftOutStep >= kMostLeftOut ? "5+ s" : std::to_string(step * kLeftOutStep) + " ms";
        if (id == kRate)
            return kRates[static_cast<size_t>(step)];
        if (id == kMemory)
            return std::to_string(step) + " s";
        if (id == kLength)
            return kLengths[static_cast<size_t>(step)];
        if (id == kPads)
            return kPadModes[static_cast<size_t>(step)];
        if (id == kLoop)
            return step < 3 ? kLoopStates[static_cast<size_t>(step)]
                   : step < 7 ? kLengths[static_cast<size_t>(step - 3)] : "Slice " + std::to_string(step - 6);
        if (id == kKept)
            return kKeepStates[static_cast<size_t>(step)];
        if (id == kSignal)
            return kSignals[static_cast<size_t>(step)];
        return id == kEnable || id == kCatch || id == kKeep ? kOffOn[static_cast<size_t>(step)] : kAligns[static_cast<size_t>(step)];
    }

    static bool writeInt(IBStream *stream, uint32_t value)
    {
        int32 done = 0;
        return stream->write(&value, 4, &done) == kResultOk && done == 4;
    }
    static bool readInt(IBStream *stream, uint32_t &value)
    {
        int32 done = 0;
        return stream->read(&value, 4, &done) == kResultOk && done == 4;
    }
    static bool writeText(IBStream *stream, const std::string &text)
    {
        auto size = static_cast<int32>(std::min<size_t>(text.size(), kMaxName));
        int32 done = 0;
        return writeInt(stream, static_cast<uint32_t>(size))
               && (size == 0
                   || (stream->write(const_cast<char *>(text.data()), size, &done) == kResultOk && done == size));
    }
    static bool readText(IBStream *stream, std::string &text)
    {
        uint32_t size = 0;
        if (!readInt(stream, size) || size > kMaxName)
            return false;
        text.resize(size);
        int32 done = 0;
        return size == 0
               || (stream->read(text.data(), static_cast<int32>(size), &done) == kResultOk
                   && done == static_cast<int32>(size));
    }

    LinkReceiver receiver_;
    linkshared::SignalWatch watch_;
    linkshared::Readout status_{kStatus, steps(kStatus)}, suggested_{kSuggested, steps(kSuggested)},
        signal_{kSignal, steps(kSignal)}, devices_{kDevices, steps(kDevices)}, tempo_{kTempo, steps(kTempo)},
        lost_{kLost, steps(kLost)}, gaps_{kGaps, steps(kGaps)}, reserve_{kReserve, steps(kReserve)},
        rate_{kRate, steps(kRate)}, leftOut_{kLeftOut, steps(kLeftOut)}, memory_{kMemory, steps(kMemory)}, loop_{kLoop, steps(kLoop)},
        kept_{kKept, steps(kKept)};
    float gain_ = 1.0f;
    Switch enable_{kEnable}, catch_{kCatch}, keep_{kKeep};
    int slot_ = -1;                       // the channel of the last block
    std::atomic<bool> loaded_{false};     // a state came
    static inline SharedDelay shared_;    // by all Receives of this host
    AutoDelay autoDelay_{shared_};
    std::atomic<bool> auto_{true};        // Delay sets itself
    int quietDelay_ = 0;                  // for how many frames echoes of its own changes may still come
    bool untoldDelay_ = false;            // the host doesn't know it yet
    static constexpr double kNone = Switch::kNone;
    double delay_ = kNone;                // as the last block left it
    std::atomic<double> takenDelay_{kNone};   // not turned by the user, until the host's knob has it
};

} // namespace linkreceive

BEGIN_FACTORY_DEF("Nightjar Solutions", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(linkreceive::kClassId), PClassInfo::kManyInstances, kVstAudioEffectClass,
           "Nightjar Receive", 0, "Instrument|Network", LAB_PLUGIN_VERSION, kVstVersionString,
           linkreceive::Plugin::createInstance)
END_FACTORY
