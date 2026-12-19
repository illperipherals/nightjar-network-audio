// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace linkshared {

enum class Signal { None, Low, Good, Clipping };   // append only

/// Sorts a signal into four coarse levels, each held for two seconds, so that the result changes
/// seldom. Audio thread only.
class SignalWatch
{
public:
    Signal update(const float *left, const float *right, int frames, float gain, double rate)
    {
        float peak = 0.0f;
        for (int i = 0; i < frames; ++i)
            peak = std::max({peak, std::fabs(left[i]), std::fabs(right[i])});
        windows_[at_] = std::max(windows_[at_], peak * gain);
        filled_ += frames;
        const float top = *std::max_element(windows_.begin(), windows_.end());
        const auto reaches = [&](Signal s, float level) { return top >= (signal_ >= s ? 0.7f * level : level); };
        signal_ = top >= kClip                         ? Signal::Clipping
                  : reaches(Signal::Good, kGood)       ? Signal::Good
                  : reaches(Signal::Low, kLow)         ? Signal::Low
                                                       : Signal::None;
        if (filled_ >= 0.25 * rate) {
            filled_ = 0;
            at_ = (at_ + 1) % windows_.size();
            windows_[at_] = 0.0f;
        }
        return signal_;
    }

private:
    static constexpr float kLow = 0.001f, kGood = 0.0316f, kClip = 0.9999f;   // -60, -30, 0 dBFS
    std::array<float, 8> windows_{};
    size_t at_ = 0;
    int filled_ = 0;
    Signal signal_ = Signal::None;
};

/// True once the session's tempo has differed from the host's for a second. It does so while the
/// host does not follow the session, so beats cannot line up.
class TempoWatch
{
public:
    bool update(double host, double session, bool others, double seconds)
    {
        if (!others || host <= 0.0 || std::fabs(host - session) <= kTolerance)
            since_ = -1.0;
        else if (since_ < 0.0)
            since_ = seconds;
        return since_ >= 0.0 && seconds - since_ >= 1.0;
    }

private:
    static constexpr double kTolerance = 0.05;   // BPM
    double since_ = -1.0;
};

/// Finds the delay that would have fitted the last minute, from how late each packet came after the
/// moment it belongs to. Independent of the delay in use. It leaves out the worst 3 of 60 seconds,
/// and stalls that no sensible delay covers, unless there is hardly anything else.
class DelayAdvisor
{
public:
    static constexpr int kStep = 10, kMax = 2000;   // ms

    void note(double lateMs)   // the network thread
    {
        float value = static_cast<float>(lateMs), old = worst_.load(std::memory_order_relaxed);
        while (value > old && !worst_.compare_exchange_weak(old, value, std::memory_order_relaxed)) {
        }
    }

    void restart(double seconds)   // a new stream
    {
        start_ = seconds;
        turn_ = seconds;
        seconds_.fill(kNothing);
        advice_ = 0;
        worst_.store(kNothing, std::memory_order_relaxed);
    }

    /// `extraMs`: what the playout needs on top. Returns 0 until there is enough to go by.
    int update(double seconds, double extraMs)
    {
        const float worst = worst_.exchange(kNothing, std::memory_order_relaxed);
        if (seconds - start_ < kJoin)
            return 0;   // the first packets of a stream come in a bunch
        seconds_[at_] = std::max(seconds_[at_], worst);
        if (seconds - turn_ >= 1.0) {
            turn_ = seconds;
            at_ = (at_ + 1) % seconds_.size();
            seconds_[at_] = kNothing;
        }
        if (seconds - start_ < kJoin + 8.0)
            return advice_;
        auto sorted = seconds_;
        std::sort(sorted.begin(), sorted.end());
        const auto from = std::upper_bound(sorted.begin(), sorted.end(), kNothing);
        const auto stalls = std::upper_bound(from, sorted.end(), kStall);
        const auto to = (stalls - from) * 10 >= sorted.end() - from ? stalls : sorted.end();
        if (from == to)
            return advice_;   // nothing came
        const double need = *(to - 1 - (to - from) / 20);
        const double wanted = std::max(0.0, need + extraMs) * 1.1 + 20.0;
        const int fresh = std::clamp(static_cast<int>(std::ceil(wanted / kStep)) * kStep, 20, kMax);
        if (fresh > advice_ || fresh <= advice_ - 2 * kStep)
            advice_ = fresh;
        return advice_;
    }

private:
    static constexpr float kNothing = -1e9f, kStall = 500.0f;   // ms
    static constexpr double kJoin = 2.0;
    std::atomic<float> worst_{kNothing};
    std::array<float, 60> seconds_{};   // filled by restart()
    size_t at_ = 0;
    double start_ = 0.0, turn_ = 0.0;
    int advice_ = 0;
};

/// How many of something there were in the last minute, in steps of ten seconds. One thread only.
class MinuteCount
{
public:
    int update(double seconds, uint64_t more)
    {
        if (turn_ < 0.0)
            turn_ = seconds;
        for (int i = 0; i < 6 && seconds - turn_ >= 10.0; ++i) {
            turn_ += 10.0;
            at_ = (at_ + 1) % buckets_.size();
            buckets_[at_] = 0;
        }
        if (seconds - turn_ >= 10.0)
            turn_ = seconds;
        buckets_[at_] += more;
        uint64_t sum = 0;
        for (uint64_t b : buckets_)
            sum += b;
        return static_cast<int>(std::min<uint64_t>(sum, 1000000));
    }

private:
    std::array<uint64_t, 6> buckets_{};
    size_t at_ = 0;
    double turn_ = -1.0;
};

} // namespace linkshared
