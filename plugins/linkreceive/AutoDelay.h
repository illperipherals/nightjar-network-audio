// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace linkreceive {

/// One delay for all Receives that set theirs by themselves: with a delay each, two channels of the same Live
/// would be out of time with each other. Lives as long as the plug-in's file is loaded. Real-time safe.
struct SharedDelay
{
    static constexpr int kPlaces = 64;
    std::atomic<int> delay{0};           // ms; 0: nobody takes part
    std::atomic<bool> lowered{false};
    std::atomic<int> members{0};
    std::array<std::atomic<bool>, kPlaces> taken{};
    std::array<std::atomic<int>, kPlaces> advice{};   // ms, what each needs; 0: not known

    int need() const
    {
        int most = 0;
        for (const auto &a : advice)
            most = std::max(most, a.load(std::memory_order_relaxed));
        return most;
    }
};

/// Sets the delay of one Receive from the suggestion. Every change is heard as a jump, so there are few: it goes down
/// once, when a minute has been measured, and up only when there are gaps that a longer delay covers.
class AutoDelay
{
public:
    static inline double measured = 50.0;       // s with a suggestion, which itself takes 10 s. Only tests change it
    static constexpr double kPause = 10.0;      // s from one raise to the next
    static constexpr int kWorthIt = 20;         // ms

    explicit AutoDelay(SharedDelay &shared) : shared_(shared) {}
    ~AutoDelay() { leave(); }
    AutoDelay(const AutoDelay &) = delete;
    AutoDelay &operator=(const AutoDelay &) = delete;

    /// `now`: the delay in use. Returns the one to use, or 0 when that is right.
    int update(double seconds, int advice, double now, bool gaps)
    {
        join();
        if (place_ >= 0)
            shared_.advice[static_cast<size_t>(place_)].store(advice, std::memory_order_relaxed);
        int common = 0;
        if (shared_.delay.compare_exchange_strong(common, static_cast<int>(std::lround(now))))
            common = static_cast<int>(std::lround(now));
        sinceRaise_ += seconds;
        known_ = advice > 0 ? known_ + seconds : 0.0;
        if (gaps && advice > common && sinceRaise_ >= kPause) {
            sinceRaise_ = 0.0;
            while (common < advice && !shared_.delay.compare_exchange_weak(common, advice)) {
            }
            common = std::max(common, advice);
        } else if (known_ >= measured && !shared_.lowered.exchange(true)) {
            if (const int need = std::max(advice, shared_.need()); need <= common - kWorthIt
                                                                   && shared_.delay.compare_exchange_strong(common, need))
                common = need;
        }
        return std::fabs(common - now) > 0.5 ? common : 0;
    }

    /// The user asks for the suggestion now. Returns the delay to use.
    int take(int advice)
    {
        join();
        if (place_ >= 0)
            shared_.advice[static_cast<size_t>(place_)].store(advice, std::memory_order_relaxed);
        const int need = std::max(advice, shared_.need());
        shared_.delay.store(need);
        shared_.lowered.store(true);
        return need;
    }

    void leave()
    {
        if (!joined_)
            return;
        joined_ = false;
        known_ = 0.0;
        sinceRaise_ = kPause;
        if (place_ >= 0) {
            shared_.advice[static_cast<size_t>(place_)].store(0, std::memory_order_relaxed);
            shared_.taken[static_cast<size_t>(place_)].store(false);
        }
        if (shared_.members.fetch_sub(1) == 1) {   // the next one starts from its own delay
            shared_.lowered.store(false);
            shared_.delay.store(0);
        }
    }

private:
    void join()
    {
        if (joined_)
            return;
        joined_ = true;
        shared_.members.fetch_add(1);
        place_ = -1;   // with more than there are places, only its own suggestion counts
        for (int i = 0; i < SharedDelay::kPlaces && place_ < 0; ++i)
            if (!shared_.taken[static_cast<size_t>(i)].exchange(true))
                place_ = i;
    }

    SharedDelay &shared_;
    bool joined_ = false;
    int place_ = -1;
    double known_ = 0.0, sinceRaise_ = kPause;
};

} // namespace linkreceive
