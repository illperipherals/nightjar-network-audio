// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "Catch.h"
#include "LoopFile.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace linkreceive {

struct ChannelName
{
    std::string peer, channel;
    bool operator==(const ChannelName &) const = default;
    auto operator<=>(const ChannelName &) const = default;
    bool empty() const { return peer.empty() && channel.empty(); }
};

enum class Align { Time, Beat, Bar };

/// What a user sees. Append only: hosts may keep the number.
enum class Status { Off, Searching, Connecting, Receiving, Gaps, InUse, TempoDiffers };   // InUse: up to 0.3

/// Subscribes to one Link Audio channel and plays it a fixed delay behind the session's timeline.
/// Each receiver is a Link peer of its own: Link keeps one listener per peer and channel, so two
/// that shared a peer could end each other's stream.
/// A worker thread owns the Link engine; the audio thread only reads a pointer. No socket exists
/// while the receiver is off.
class LinkReceiver
{
public:
    static constexpr int kSlots = 16;

    /// How long a channel may be there without usable audio before Receive opens a new Link peer: the
    /// first time, and each time after that. Only tests change them.
    struct Waits
    {
        std::chrono::milliseconds first, next;
    };
    static inline Waits waits{std::chrono::seconds(12), std::chrono::seconds(60)};

    LinkReceiver();
    ~LinkReceiver();
    LinkReceiver(const LinkReceiver &) = delete;
    LinkReceiver &operator=(const LinkReceiver &) = delete;

    // Not real-time
    /// Where kept loops go, before start(). Empty: there is no card
    void setLoopFolder(std::string folder) { loopFolder_ = std::move(folder); }
    void start();
    void stop();
    void setFormat(double rate) { rate_.store(rate, std::memory_order_relaxed); }
    /// What a slot stands for. The slots go round "Auto" and the channels that exist, so none is empty.
    /// The slot in use keeps its meaning while channels come and go.
    std::string slotText(int slot) const;
    /// The channel a project was saved with. IDs do not survive a restart of the peer, names do.
    ChannelName pinned() const;
    void pin(int slot, ChannelName name);

    // Real-time safe
    void setEnabled(bool on) { enabled_.store(on, std::memory_order_relaxed); }
    void setSlot(int slot) { slot_.store(slot, std::memory_order_relaxed); }   // 0 = automatic
    void setLatencySamples(uint32_t samples) { latency_.store(samples, std::memory_order_relaxed); }
    void setHostTempo(double tempo) { hostTempo_.store(tempo, std::memory_order_relaxed); }
    Status status() const { return status_.load(std::memory_order_relaxed); }
    int suggestedDelay() const { return suggested_.load(std::memory_order_relaxed); }   // ms, 0 = unknown
    // For the details, all 0 while off. Counts are those of the last minute.
    int peers() const { return peers_.load(std::memory_order_relaxed); }
    int lost() const { return lost_.load(std::memory_order_relaxed); }
    int gaps() const { return gaps_.load(std::memory_order_relaxed); }
    int leftOut() const { return leftOut_.load(std::memory_order_relaxed); }   // ms that the sender skipped
    int reserve() const { return reserve_.load(std::memory_order_relaxed); }   // ms, lowest of the last second; -1: nothing plays
    int streamRate() const { return streamRate_.load(std::memory_order_relaxed); }   // Hz
    double sessionTempo() const { return sessionTempo_.load(std::memory_order_relaxed); }
    // Since start(), for the log and the tests
    uint64_t rejected() const { return rejected_.load(std::memory_order_relaxed); }     // packets: format, or another session
    int reconnects() const { return reconnects_.load(std::memory_order_relaxed); }      // audio asked for again
    int peerResets() const { return peerResets_.load(std::memory_order_relaxed); }      // new Link peers
    bool process(float *left, float *right, int frames, double delaySeconds, Align align);
    /// After process(), with what it returned: remembers the block, and plays the loop or a slice in its place.
    bool perform(float *left, float *right, int frames, int bars, bool heard, const Catch::Event *events, int count);
    /// The loop, for the audio thread. Null until the receiver was switched on for the first time.
    const Catch *caught() const { return catch_.load(std::memory_order_acquire); }
    /// How it stands with keeping the loop that is there now. Catch::Kind::Keep asks for it.
    KeepStatus keepStatus() const;

private:
    struct Engine;
    void run();
    void open(double tempo);
    void close();
    ChannelName meaning(int slot) const;   // with names_ held
    bool known(const ChannelName &name) const;
    ChannelName settleSlot();
    void choose(const ChannelName &wanted);
    void report();
    void updateStatus();
    void updateDetails();
    void saveLoop();

    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool quit_ = false;

    std::atomic<bool> enabled_{false}, inProcess_{false};
    std::atomic<int> slot_{0};
    std::atomic<Status> status_{Status::Off};
    std::atomic<int> suggested_{0}, peers_{0}, lost_{0}, gaps_{0}, leftOut_{0}, reserve_{-1}, streamRate_{0};
    std::atomic<uint64_t> rejected_{0};
    std::atomic<int> reconnects_{0}, peerResets_{0};
    std::atomic<double> sessionTempo_{0.0};
    std::atomic<Engine *> engine_{nullptr};
    std::unique_ptr<Engine> owned_;   // worker thread only
    // Not part of the engine: a loop goes on while the network is away and the engine is made anew.
    // Made when first switched on, then kept until the end
    std::atomic<Catch *> catch_{nullptr};
    std::unique_ptr<Catch> memory_;
    std::atomic<int> keptNumber_{0};   // of the last loop that was written, with keptStatus_ set before it
    std::atomic<KeepStatus> keptStatus_{KeepStatus::None};
    std::string loopFolder_;
    ChannelName heardFrom_;            // worker thread only: what was subscribed to last
    Catch::Clock clock_;   // audio thread only: of the last process()

    mutable std::mutex names_;   // never taken on the audio thread
    std::vector<ChannelName> list_;
    ChannelName pinned_;       // what the slot in use stands for, empty for "Auto"
    ChannelName remembered_;   // stays in the round while it is offline
    int pinnedSlot_ = 0;
    bool listed_ = false;      // open for long enough to tell who is offline

    std::atomic<double> rate_{48000.0}, hostTempo_{0.0};
    std::atomic<uint32_t> latency_{0}, worstNanos_{0}, resets_{0};
    std::atomic<uint64_t> blocks_{0};
    std::atomic<int> lastFrames_{0};
};

} // namespace linkreceive
