// SPDX-License-Identifier: GPL-2.0-or-later
// Nightjar Send: a stereo pass-through that also publishes its input as a Link Audio channel.
// It never changes the session's tempo or transport. Based on the structure of NI's Spur example.
#include "LinkSender.h"
#include "../linkshared/Readouts.h"

#include "dsp/Denormals.h"
#include "vst/ParamEffect.h"
#include "vst/State.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstchannelcontextinfo.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace linksend {

const FUID kClassId(0x4C5B5903, 0x2ADE4E68, 0xA790B058, 0xC40B0E28);

// Append only: saved states use the numbers
enum Param : ParamID { kEnable, kLevel, kStatus, kSignal, kName, kDevices, kTempo, kSkipped, kNumParams };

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
}};

constexpr std::array<const char *, 2> kOffOn = {"Off", "On"};
constexpr std::array<const char *, 5> kStatuses = {"Off", "Waiting", "Sending", "Tempo differs", "In use"};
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
        for (ParamID id : {kEnable, kStatus, kSignal, kName, kDevices, kSkipped})   // not the tempo: too many to list
            parameters.getParameter(id)->getInfo().stepCount = steps(id);
        addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        sender_.stop();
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
        char text[32];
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
        for (auto *readout : {&status_, &signal_, &devices_, &tempo_, &skipped_})
            readout->resend();   // the state put back what they showed when it was saved
        return result;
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
        sender_.setName(stepOf(normalized(kName), steps(kName)));
        sender_.setEnabled(on);
        status_.send(static_cast<int>(sender_.status()), data.inputParameterChanges, data.outputParameterChanges);
        devices_.send(sender_.peers(), data.inputParameterChanges, data.outputParameterChanges);
        tempo_.send(linkshared::tempoStep(sender_.sessionTempo()), data.inputParameterChanges, data.outputParameterChanges);
        skipped_.send(sender_.skipped(), data.inputParameterChanges, data.outputParameterChanges);
        if (const ProcessContext *c = data.processContext)
            sender_.noteHostContext(c->state, (c->state & ProcessContext::kTempoValid) != 0, c->tempo);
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
        // Silence is sent too, so that the stream has no holes.
        const float gain = static_cast<float>(plain(kLevel));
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
        default: return 0;
        }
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
        default: break;
        }
        // The name in use shows its number when another sender has the same one.
        const int number = step == stepOf(normalized(kName), steps(kName)) ? sender_.number() : 0;
        return kNames[i] + (number > 1 ? " " + std::to_string(number) : std::string());
    }

    LinkSender sender_;
    linkshared::SignalWatch watch_;
    linkshared::Readout status_{kStatus, steps(kStatus)}, signal_{kSignal, steps(kSignal)},
        devices_{kDevices, steps(kDevices)}, tempo_{kTempo, steps(kTempo)}, skipped_{kSkipped, steps(kSkipped)};
};

} // namespace linksend

BEGIN_FACTORY_DEF("Nightjar Solutions", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(linksend::kClassId), PClassInfo::kManyInstances, kVstAudioEffectClass, "Nightjar Send", 0,
           "Fx|Network", LAB_PLUGIN_VERSION, kVstVersionString, linksend::Plugin::createInstance)
END_FACTORY
