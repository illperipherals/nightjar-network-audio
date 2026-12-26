// SPDX-License-Identifier: GPL-2.0-or-later
// Nightjar Send: a stereo pass-through that also publishes its input as a Link Audio channel.
// It never changes the session's tempo or transport. Based on the structure of NI's Spur example.
#include "LinkSender.h"
#include "SoundName.h"
#include "Stems.h"
#include "../linkshared/Readouts.h"

#include "dsp/Denormals.h"
#include "vst/ParamEffect.h"
#include "vst/State.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstchannelcontextinfo.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "base/source/fstreamer.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace linksend {

const FUID kClassId(0x4C5B5903, 0x2ADE4E68, 0xA790B058, 0xC40B0E28);

// Append only: saved states use the numbers
enum Param : ParamID { kEnable, kLevel, kStatus, kSignal, kName, kDevices, kTempo, kSkipped, kRecord, kStems, kLength, kSound, kNumParams };

using lab::vst::Display;
using lab::vst::Scale;
inline const std::array<lab::vst::ParamSpec, kNumParams> kParams = {{
    {STR16("Enable"), STR16("Enable"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Send Level"), STR16("Level"), STR16("dB"), Scale::Squared, Display::Decibels, 0.0, 1.0, 1.0},
    {STR16("Status"), STR16("Status"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Signal"), STR16("Signal"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Channel Name"), STR16("Name"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Devices"), STR16("Devices"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Link Tempo"), STR16("Tempo"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Skipped"), STR16("Skipped"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Record Stems"), STR16("Record"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Stems"), STR16("Stems"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Stems Length"), STR16("Length"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
    {STR16("Sound Name"), STR16("Sound"), STR16(""), Scale::Linear, Display::Percent, 0.0, 1.0, 0.0},
}};

constexpr std::array<const char *, 2> kOffOn = {"Off", "On"};
constexpr std::array<const char *, 5> kStatuses = {"Off", "Waiting", "Sending", "Tempo differs", "In use"};
constexpr std::array<const char *, 7> kStemStatuses = {"Ready", "Recording", "Saving", "Saved", "No card", "Can't write", "Card full"};
constexpr int kLongest = 14400;   // seconds; a take ends before, at 4 GB a file
constexpr std::array<const char *, 4> kSignals = {"None", "Low", "Good", "Clipping"};

class Plugin : public lab::vst::ParamEffect, public IAudioPresentationLatency, public ChannelContext::IInfoListener
{
public:
    Plugin() : ParamEffect(kParams, lab::vst::stateMagic('M', 'P', 'L', 'S'), 1) {}

    static FUnknown *createInstance(void *) { return static_cast<IAudioProcessor *>(new Plugin); }

    tresult PLUGIN_API initialize(FUnknown *context) override
    {
        const tresult result = ParamEffect::initialize(context);
        if (result != kResultOk)
            return result;
        for (ParamID id : {kEnable, kStatus, kSignal, kName, kDevices, kSkipped, kRecord, kStems, kLength, kSound})   // not the tempo: too many to list
            parameters.getParameter(id)->getInfo().stepCount = steps(id);
        addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        give(readSoundName(soundNameFile()));
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        sender_.stop();
        if (stems_) {
            stems_->recorder.remove(track_);
            track_.reset();
            Stems::release(stems_);
        }
        return ParamEffect::terminate();
    }

    tresult PLUGIN_API getParamStringByValue(ParamID id, ParamValue value, String128 string) override
    {
        const int count = steps(id);
        if (count == 0)
            return ParamEffect::getParamStringByValue(id, value, string);
        toUtf16(textOf(id, stepOf(value, count)), string, 128);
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

    tresult PLUGIN_API setState(IBStream *stream) override
    {
        const tresult result = ParamEffect::setState(stream);
        if (result == kResultOk) {
            const SoundName name = readName(stream);
            // A state with Sound Name off says nothing about the name: Maschine may set one right after it adds a Send
            if (name.step > 0 || stepOf(normalized(kSound), steps(kSound)) > 0)
                give(name);
        }
        for (auto *readout : {&status_, &signal_, &devices_, &tempo_, &skipped_, &stemStatus_, &length_})
            readout->resend();   // the state put back what they showed when it was saved
        // A project that was saved during a recording must not begin one when it opens.
        ignoreUntil_.store(nanos() + kSettleNanos, std::memory_order_relaxed);
        setNormalized(kRecord, 0.0);
        recordShown_.store(-1, std::memory_order_relaxed);
        return result;
    }

    /// The exact name comes after the parameters. Versions without it don't read on.
    tresult PLUGIN_API getState(IBStream *stream) override
    {
        const tresult result = ParamEffect::getState(stream);
        const int given = given_.load(std::memory_order_relaxed);
        if (result != kResultOk || given == 0)
            return result;
        const std::string text = nameText(given >> kStepBits);
        IBStreamer out(stream, kLittleEndian);
        const auto size = static_cast<uint32>(text.size());
        return out.writeInt32u(kNameMagic) && out.writeInt32u(static_cast<uint32>(given & kStepMask)) && out.writeInt32u(size)
                       && out.writeRaw(text.data(), static_cast<TSize>(size)) == static_cast<TSize>(size)
                   ? kResultOk : kResultFalse;
    }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement *in, int32 numIns, SpeakerArrangement *out,
                                          int32 numOuts) override
    {
        if (numIns == 1 && numOuts == 1 && in[0] == SpeakerArr::kStereo && out[0] == SpeakerArr::kStereo)
            return ParamEffect::setBusArrangements(in, 1, out, 1);
        return kResultFalse;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override
    {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API setupProcessing(ProcessSetup &setup) override
    {
        sender_.setFormat(setup.sampleRate, setup.maxSamplesPerBlock);
        return ParamEffect::setupProcessing(setup);
    }

    tresult PLUGIN_API setActive(TBool state) override
    {
        if (state && !stems_) {
            ignoreUntil_.store(nanos() + kSettleNanos, std::memory_order_relaxed);
            stems_ = Stems::get();
            track_ = stems_->recorder.add(nameText(nameNow()));
        }
        hand_ = {};
        if (state)
            sender_.start();   // stays up over deactivation, so that peers keep the channel
        return ParamEffect::setActive(state);
    }

    tresult PLUGIN_API setAudioPresentationLatencySamples(BusDirection dir, int32 bus, uint32 latency) override
    {
        if (dir == kOutput && bus == 0)
            sender_.setLatencySamples(latency);
        return kResultOk;
    }

    /// The name of the track. Only logged: it is not known whether Maschine ever tells it.
    tresult PLUGIN_API setChannelContextInfos(IAttributeList *list) override
    {
        String128 name = {};
        char text[128] = {};
        if (list && list->getString(ChannelContext::kChannelNameKey, name, sizeof(name)) == kResultOk)
            UString(name, 128).toAscii(text, sizeof(text));
        fprintf(stderr, "NightjarSend: the host says it is on \"%s\"\n", text);
        return kResultOk;
    }

    tresult PLUGIN_API process(ProcessData &data) override
    {
        const lab::dsp::ScopedFlushDenormals flushDenormals;
        applyParameterChanges(data.inputParameterChanges);
        const bool on = normalized(kEnable) >= 0.5;
        sender_.setName(nameNow());
        sender_.setEnabled(on);
        status_.send(static_cast<int>(sender_.status()), data.inputParameterChanges, data.outputParameterChanges);
        devices_.send(sender_.peers(), data.inputParameterChanges, data.outputParameterChanges);
        tempo_.send(linkshared::tempoStep(sender_.sessionTempo()), data.inputParameterChanges, data.outputParameterChanges);
        skipped_.send(sender_.skipped(), data.inputParameterChanges, data.outputParameterChanges);
        record(data);
        if (const ProcessContext *c = data.processContext)
            sender_.noteHostContext(c->state, (c->state & ProcessContext::kTempoValid) != 0, c->tempo);
        if (data.numSamples <= 0 || data.numOutputs < 1 || data.outputs[0].numChannels < 2)
            return kResultOk;

        const int64_t project = data.processContext ? data.processContext->projectTimeSamples : 0;
        const int64_t position = stems_ ? stems_->clock.tick(hand_, data.numSamples, project, nanos(), processSetup.sampleRate) : 0;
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
        // Silence is sent too, so that the stream has no holes.
        const float gain = static_cast<float>(plain(kLevel));
        if (stems_)
            track_->push(out[0], out[1], data.numSamples, position, gain);
        sender_.process(out[0], out[1], data.numSamples, gain);
        const auto signal = watch_.update(out[0], out[1], data.numSamples, on ? gain : 0.0f, processSetup.sampleRate);
        signal_.send(static_cast<int>(signal), data.inputParameterChanges, data.outputParameterChanges);
        return kResultOk;
    }

    OBJ_METHODS(Plugin, ParamEffect)
    DEFINE_INTERFACES
        DEF_INTERFACE(IAudioPresentationLatency)
        DEF_INTERFACE(ChannelContext::IInfoListener)
    END_DEFINE_INTERFACES(ParamEffect)
    REFCOUNT_METHODS(ParamEffect)

private:
    static int64_t nanos() { return std::chrono::steady_clock::now().time_since_epoch().count(); }

    /// One button for all Sends: each shows whether a take runs, and turning any of them starts or
    /// ends it. Audio thread.
    void record(ProcessData &data)
    {
        if (!stems_)
            return;
        auto &recorder = stems_->recorder;
        const int64_t now = nanos();
        for (int32 i = 0, n = data.inputParameterChanges ? data.inputParameterChanges->getParameterCount() : 0; i < n; ++i)
            if (auto *queue = data.inputParameterChanges->getParameterData(i); queue && queue->getParameterId() == kRecord) {
                int32 offset = 0;
                ParamValue value = 0.0;
                if (queue->getPoint(queue->getPointCount() - 1, offset, value) != kResultOk)
                    continue;
                const int turned = value >= 0.5;
                recordShown_.store(turned, std::memory_order_relaxed);
                // Maschine sends back, late, what it was told: that is no turn.
                if (now >= ignoreUntil_.load(std::memory_order_relaxed) && now - toldAt_[static_cast<size_t>(turned)] > kEchoNanos)
                    recorder.request(turned != 0);
            }
        const StemStatus status = recorder.status();
        const int on = recorder.requested();
        if (on != recordShown_.load(std::memory_order_relaxed) && data.outputParameterChanges
            && linkshared::Readout::tell(data.outputParameterChanges, kRecord, on)) {
            toldAt_[static_cast<size_t>(on)] = now;
            recordShown_.store(on, std::memory_order_relaxed);
            setNormalized(kRecord, on);
        }
        stemStatus_.send(static_cast<int>(status), data.inputParameterChanges, data.outputParameterChanges);
        length_.send(recorder.seconds(), data.inputParameterChanges, data.outputParameterChanges);
        track_->setName(nameText(nameNow()));
        recorder.setRate(processSetup.sampleRate);
        if (const ProcessContext *c = data.processContext; c && (c->state & ProcessContext::kTempoValid))
            recorder.setTempo(c->tempo);
    }

    static constexpr int steps(ParamID id)
    {
        switch (id) {
        case kEnable: return 1;
        case kStatus: return static_cast<int>(kStatuses.size()) - 1;
        case kSignal: return static_cast<int>(kSignals.size()) - 1;
        case kName: return static_cast<int>(kNames.size()) - 1;
        case kDevices: return linkshared::kMostDevices;
        case kTempo: return linkshared::kTempoSteps;
        case kSkipped: return linkshared::kMostCounted;
        case kRecord: return 1;
        case kStems: return static_cast<int>(kStemStatuses.size()) - 1;
        case kLength: return kLongest;
        case kSound: return static_cast<int>(kSoundNames.size()) - 1;
        default: return 0;
        }
    }
    /// Beside the plug-in's own VST folder, where the script writes it
    static std::string soundNameFile()
    {
        const std::string stems = Stems::folder();
        const auto at = stems.rfind('/');
        return at == std::string::npos ? std::string() : stems.substr(0, at) + "/Nightjar Sound Name.txt";
    }
    static SoundName readName(IBStream *stream)
    {
        IBStreamer in(stream, kLittleEndian);
        uint32 magic = 0, step = 0, size = 0;
        char text[kLongestName];
        if (!in.readInt32u(magic) || magic != kNameMagic || !in.readInt32u(step) || step == 0 || step >= kSoundNames.size()
            || !in.readInt32u(size) || size == 0 || size > sizeof(text)
            || in.readRaw(text, static_cast<TSize>(size)) != static_cast<TSize>(size))
            return {};
        return {static_cast<int>(step), cleanName({text, size})};
    }
    void give(const SoundName &name)
    {
        const int index = name.step > 0 && !name.text.empty() ? ExtraNames::add(name.text) : -1;
        given_.store(index < 0 ? 0 : index << kStepBits | name.step, std::memory_order_relaxed);
    }
    int nameNow() const
    {
        const int given = given_.load(std::memory_order_relaxed);
        if (given != 0 && stepOf(normalized(kSound), steps(kSound)) == (given & kStepMask))
            return given >> kStepBits;
        return nameIndex(stepOf(normalized(kName), steps(kName)), stepOf(normalized(kSound), steps(kSound)));
    }
    static int stepOf(double value, int count) { return std::min(count, static_cast<int>(value * (count + 1))); }
    std::string textOf(ParamID id, int step) const
    {
        const auto i = static_cast<size_t>(step);
        switch (id) {
        case kEnable: return kOffOn[i];
        case kStatus: return kStatuses[i];
        case kSignal: return kSignals[i];
        case kDevices: return std::to_string(step);
        case kTempo: return linkshared::tempoText(step);
        case kSkipped: return linkshared::countText(step);
        case kRecord: return kOffOn[i];
        case kStems: return kStemStatuses[i];
        case kLength: {
            const std::string seconds = std::to_string(step % 60);
            return std::to_string(step / 60) + (seconds.size() < 2 ? ":0" : ":") + seconds;
        }
        default: break;
        }
        // The name in use shows its number when another sender has the same one.
        const bool isSound = id == kSound;
        const int given = given_.load(std::memory_order_relaxed);
        const bool isGiven = isSound && given != 0 && step == (given & kStepMask);
        const int index = isGiven ? given >> kStepBits : isSound ? nameIndex(0, step) : step;
        const int number = index == nameNow() && !(isSound && step == 0) ? sender_.number() : 0;
        const std::string name = isGiven ? nameText(index) : isSound ? kSoundNames[i] : kNames[i];
        return number > 1 ? name + " " + std::to_string(number) : name;
    }

    // The exact name of the sound and the step of Sound Name that it stands for, in one value: 0 is none
    static constexpr int kStepBits = 8, kStepMask = (1 << kStepBits) - 1;
    static constexpr uint32 kNameMagic = lab::vst::stateMagic('N', 'A', 'M', 'E');
    std::atomic<int> given_{0};

    LinkSender sender_;
    linkshared::SignalWatch watch_;
    linkshared::Readout status_{kStatus, steps(kStatus)}, signal_{kSignal, steps(kSignal)},
        devices_{kDevices, steps(kDevices)}, tempo_{kTempo, steps(kTempo)}, skipped_{kSkipped, steps(kSkipped)},
        stemStatus_{kStems, steps(kStems)}, length_{kLength, steps(kLength)};

    static constexpr int64_t kSettleNanos = 2'000'000'000, kEchoNanos = 1'000'000'000;
    std::shared_ptr<Stems> stems_;         // from the first setActive() to terminate()
    std::shared_ptr<StemTrack> track_;
    StemClock::Hand hand_;                 // audio thread
    std::array<int64_t, 2> toldAt_{INT64_MIN / 2, INT64_MIN / 2};   // audio thread
    std::atomic<int64_t> ignoreUntil_{0};
    std::atomic<int> recordShown_{-1};
};

} // namespace linksend

BEGIN_FACTORY_DEF("Nightjar Solutions", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(linksend::kClassId), PClassInfo::kManyInstances, kVstAudioEffectClass, "Nightjar Send", 0,
           "Fx|Network", LAB_PLUGIN_VERSION, kVstVersionString, linksend::Plugin::createInstance)
END_FACTORY
