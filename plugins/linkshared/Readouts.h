// SPDX-License-Identifier: GPL-2.0-or-later
// What both Link plug-ins show: the signal, the tempo warning, and how a value gets to the display.
#pragma once

#include "pluginterfaces/vst/ivstparameterchanges.h"

#include "Watch.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <string>

namespace linkshared {

/// A parameter that only displays. Maschine hides read-only parameters, so it is a normal one that
/// goes back to the truth when it is turned. It is sent only when it changes: a host may count every
/// value as an edit.
class Readout
{
public:
    Readout(Steinberg::Vst::ParamID id, int steps) : id_(id), steps_(steps) {}

    void resend() { sent_.store(-1, std::memory_order_relaxed); }

    // Audio thread. Returns whether the user turned it. Maschine also sends back, late, what it was
    // told, so a value that was shown not long ago is no turn.
    bool send(int step, Steinberg::Vst::IParameterChanges *turned, Steinberg::Vst::IParameterChanges *changes)
    {
        bool moved = false;
        for (Steinberg::int32 i = 0, n = turned ? turned->getParameterCount() : 0; i < n; ++i)
            if (auto *queue = turned->getParameterData(i); queue && queue->getParameterId() == id_) {
                const int shown = sent_.load(std::memory_order_relaxed);
                const auto is = [&](double v, int s) { return std::fabs(v - static_cast<double>(s) / steps_) <= 1e-4; };
                Steinberg::int32 offset = 0;
                Steinberg::Vst::ParamValue value = 0.0;
                if (queue->getPoint(queue->getPointCount() - 1, offset, value) == Steinberg::kResultOk) {
                    if (shown >= 0 && is(value, shown))
                        continue;   // it shows the truth already
                    moved = shown >= 0
                            && std::none_of(recent_.begin(), recent_.end(), [&](int s) { return s >= 0 && is(value, s); });
                }
                resend();
            }
        step = std::clamp(step, 0, steps_);
        if (changes && step != sent_.load(std::memory_order_relaxed)
            && tell(changes, id_, static_cast<double>(step) / steps_)) {
            if (step != recent_[at_]) {
                at_ = (at_ + 1) % recent_.size();
                recent_[at_] = step;
            }
            sent_.store(step, std::memory_order_relaxed);
        }
        return moved;
    }

    static bool tell(Steinberg::Vst::IParameterChanges *changes, Steinberg::Vst::ParamID id, double value)
    {
        Steinberg::int32 index = 0;
        auto *queue = changes->addParameterData(id, index);
        return queue && queue->addPoint(0, value, index) == Steinberg::kResultOk;
    }

private:
    Steinberg::Vst::ParamID id_;
    int steps_;
    std::atomic<int> sent_{-1};
    // Audio thread: the values last sent
    std::array<int, 64> recent_ = [] { std::array<int, 64> none; none.fill(-1); return none; }();
    size_t at_ = 0;
};

// The details that both plug-ins show
inline constexpr int kMostCounted = 100, kMostDevices = 32, kTempoSteps = 9990;   // tempo in tenths

inline std::string countText(int step) { return step >= kMostCounted ? "100+" : std::to_string(step); }
inline int tempoStep(double bpm) { return static_cast<int>(std::lround(bpm * 10.0)); }
/// Without "BPM": Maschine squeezes a text that is too wide, and made "1200BPM" of "120.0 BPM".
inline std::string tempoText(int step)
{
    return step == 0 ? "--" : std::to_string(step / 10) + "." + std::to_string(step % 10);
}

} // namespace linkshared
