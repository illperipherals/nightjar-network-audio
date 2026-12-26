// SPDX-License-Identifier: GPL-2.0-or-later
// Records several stereo tracks of one process to WAV files that start and end on the same sample.
// Knows nothing of Link or VST3, so it can be tested alone.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace linksend {

/// What a user sees. Append only: hosts may keep the number.
enum class StemStatus { Ready, Recording, Saving, Saved, NoCard, CannotWrite, CardFull };

/// One track. The audio thread copies blocks into a queue; the recorder's thread writes them out.
class StemTrack
{
public:
    /// `name` must have static storage.
    explicit StemTrack(const char *name) : name_(name) {}

    void setName(const char *name) { name_.store(name, std::memory_order_relaxed); }   // for the next take

    /// Audio thread; never allocates, locks or does I/O. `position` is the block's place, in samples,
    /// on a clock that all tracks share.
    void push(const float *left, const float *right, int frames, int64_t position, float gain);

private:
    friend class StemRecorder;
    struct Block { int64_t position; uint32_t frames; };
    static constexpr uint32_t kFrames = 1u << 19;   // 10.9 s at 48 kHz: a card can pause for seconds
    static constexpr uint32_t kBlocks = 1u << 14;
    struct Queue
    {
        std::vector<float> samples = std::vector<float>(size_t{kFrames} * 2);
        std::vector<Block> blocks = std::vector<Block>(kBlocks);
        std::atomic<uint64_t> written{0}, read{0};               // frames
        std::atomic<uint32_t> blocksWritten{0}, blocksRead{0};
        std::atomic<uint64_t> dropped{0};                        // frames that found no room
    };

    std::atomic<const char *> name_;
    std::atomic<Queue *> queue_{nullptr};   // null unless a take runs
    std::atomic<bool> inPush_{false};
};

class StemRecorder
{
public:
    struct Figures   // of the current or last take
    {
        std::string folder;
        double seconds = 0, worstWriteMs = 0, worstSyncMs = 0, fullestQueue = 0;   // fullestQueue: 0 to 1
        uint64_t bytes = 0, dropped = 0;   // dropped: frames replaced by silence because the card was too slow
        int files = 0, error = 0;          // error: errno
    };
    struct Options
    {
        std::string folder;                        // each take gets a folder in it. Empty: no card
        uint64_t keepFree = 200'000'000;           // bytes to leave on the card
        uint64_t longestFile = 4'000'000'000;      // WAV and FAT32 end at 4 GiB
        std::function<void(const Figures &)> finished;   // on the recorder's thread
    };

    explicit StemRecorder(Options options);
    ~StemRecorder();   // completes the take

    std::shared_ptr<StemTrack> add(const char *name);       // not real-time
    void remove(const std::shared_ptr<StemTrack> &track);   // not real-time. A running take keeps its file

    // Real-time safe
    void request(bool on) { wanted_.store(on, std::memory_order_relaxed); }
    bool requested() const { return wanted_.load(std::memory_order_relaxed); }
    void setRate(double rate) { rate_.store(rate, std::memory_order_relaxed); }
    void setTempo(double bpm) { tempo_.store(bpm, std::memory_order_relaxed); }   // for the take's name; 0: none
    void setCopies(int copies) { copies_.store(copies, std::memory_order_relaxed); }   // to test the load
    StemStatus status() const { return status_.load(std::memory_order_acquire); }
    int seconds() const { return seconds_.load(std::memory_order_relaxed); }
    int error() const { return error_.load(std::memory_order_relaxed); }

private:
    struct Lane;
    struct Take;
    void run();
    std::unique_ptr<Take> begin();
    void join(Take &take);
    bool orphaned(const Take &take);
    bool write(Take &take, bool last);
    bool drain(Take &take, Lane &lane);
    bool put(Take &take, Lane &lane, const uint8_t *bytes, size_t size);
    bool silence(Take &take, Lane &lane, int64_t until);
    bool openFiles(Take &take, Lane &lane);
    bool save(Take &take, Lane &lane);
    void finish(Take &take);

    const Options options_;
    std::atomic<bool> wanted_{false};
    std::atomic<int> copies_{1}, seconds_{0}, error_{0};
    std::atomic<double> rate_{48000.0}, tempo_{0.0};
    std::atomic<StemStatus> status_{StemStatus::Ready};

    std::mutex mutex_;   // never taken on an audio thread, nor held during I/O
    std::condition_variable wake_;
    bool quit_ = false;
    std::vector<std::shared_ptr<StemTrack>> tracks_;
    std::thread thread_;
};

} // namespace linksend
