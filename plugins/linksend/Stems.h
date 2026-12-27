// SPDX-License-Identifier: GPL-2.0-or-later
// What all Sends of the process share: the recorder of their stems, and the colors of their sounds.
#pragma once

#include "SoundColor.h"
#include "StemRecorder.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include <dlfcn.h>

namespace linksend {

/// A sample clock that all Sends agree on. Maschine offers none: its continuous time is not valid,
/// and its project time stands still while it is stopped. But it runs every plug-in once in each
/// cycle, and never starts a cycle before the last one has ended. So whoever comes first in a cycle
/// moves the clock on, and the others find it moved. While Maschine plays, its project time also
/// tells the cycles apart, which corrects a Send that got it wrong.
class StemClock
{
public:
    struct Hand { int64_t at = -1; };   // one for each Send, on its audio thread. New after a pause

    /// Real-time safe. The position of this block, in samples. `project` is the host's project time.
    int64_t tick(Hand &hand, int frames, int64_t project, int64_t nanos, double rate)
    {
        const uint64_t tag = static_cast<uint64_t>(project) & kTagMask;
        uint64_t now = state_.load(std::memory_order_acquire);
        bool first = tag != (now & kTagMask) || hand.at == position(now);
        // One that is new can't know who was first in this cycle. Those of one cycle come close
        // together, so if the clock was moved a while ago, this is a new cycle.
        while (hand.at < 0 && !first) {
            const bool known = begunAt_.load(std::memory_order_acquire) == position(now);
            const int64_t begun = begun_.load(std::memory_order_acquire);
            const uint64_t again = state_.load(std::memory_order_acquire);
            if (again == now) {
                // Not known: another one is moving it at this moment, or nobody has yet
                first = known ? static_cast<double>(nanos - begun) > 0.5e9 * frames / rate : position(now) == 0;
                break;
            }
            now = again;   // moved meanwhile, so `begun` may be of either cycle
            first = tag != (now & kTagMask);
        }
        if (first) {
            const int length = length_.load(std::memory_order_acquire);
            const uint64_t next = static_cast<uint64_t>(position(now) + (length > 0 ? length : frames)) << kTagBits | tag;
            if (state_.compare_exchange_strong(now, next, std::memory_order_acq_rel)) {
                now = next;
                length_.store(frames, std::memory_order_release);
                begun_.store(nanos, std::memory_order_release);
                begunAt_.store(position(now), std::memory_order_release);   // last: says that begun_ is ready
            }   // else another Send has just moved it, and `now` is where to
        }
        hand.at = position(now);
        return hand.at;
    }

private:
    // One value, so that nobody sees the position of one cycle with the project time of another.
    // 40 bits of samples are 265 days at 48 kHz.
    static constexpr int kTagBits = 24;
    static constexpr uint64_t kTagMask = (uint64_t{1} << kTagBits) - 1;
    static int64_t position(uint64_t state) { return static_cast<int64_t>(state >> kTagBits); }

    std::atomic<uint64_t> state_{0};   // position 0: not begun
    std::atomic<int64_t> begun_{0}, begunAt_{-1};
    std::atomic<int> length_{0};   // of the cycle at the position
};

struct Stems
{
    StemClock clock;
    StemRecorder recorder{options()};
    std::shared_ptr<ColorTeller> colors = std::make_shared<ColorTeller>(beside("Nightjar Colors.txt"));

    /// Not real-time. The first Send creates it, and the last one to let go ends it.
    static std::shared_ptr<Stems> get()
    {
        std::lock_guard<std::mutex> lock(gate());
        auto stems = current().lock();
        if (!stems)
            current() = stems = std::make_shared<Stems>();
        return stems;
    }
    static void release(std::shared_ptr<Stems> &stems)
    {
        std::lock_guard<std::mutex> lock(gate());   // none may start while the last one completes its files
        stems.reset();
    }

    /// The plug-in runs from <card>/Native Instruments/VST: the takes and the files of the scripts are
    /// beside that folder.
    static std::string folder() { return beside("Nightjar Stems"); }
    static std::string beside(const char *name)
    {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<void *>(&Stems::beside), &info) || !info.dli_fname)
            return {};
        const std::string path = info.dli_fname;
        const auto at = path.rfind("/VST/");
        return at == std::string::npos ? std::string() : path.substr(0, at) + "/" + name;
    }

private:
    static StemRecorder::Options options()
    {
        StemRecorder::Options o;
        o.folder = folder();
        o.finished = [](const StemRecorder::Figures &f) {
            fprintf(stderr, "NightjarSend: stems \"%s\" files=%d seconds=%.1f dropped=%llu error=%d worst_write_ms=%.0f "
                            "worst_sync_ms=%.0f fullest=%.2f\n", f.folder.c_str(), f.files, f.seconds,
                    static_cast<unsigned long long>(f.dropped), f.error, f.worstWriteMs, f.worstSyncMs, f.fullestQueue);
        };
        return o;
    }
    // Never destroyed: an unloaded plug-in must leave no work for the end of the process.
    static std::mutex &gate() { static auto *m = new std::mutex; return *m; }
    static std::weak_ptr<Stems> &current() { static auto *w = new std::weak_ptr<Stems>; return *w; }
};

} // namespace linksend
