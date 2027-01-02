// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "SendBoard.h"
#include "SoundColor.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace linksend {

/// Append only: projects keep the number.
inline constexpr std::array<const char *, 20> kNames = {
    "Maschine+ Send", "Drums", "Percussion", "Bass",   "Synth",  "Keys",   "Guitar", "Vocals", "Strings", "FX",
    "Loop",           "Mix",   "Send 1",     "Send 2", "Send 3", "Send 4", "Send 5", "Send 6", "Send 7",  "Send 8"};

/// Names for the single sounds of a group. The first means none: the name comes from kNames. A list of
/// its own, because a longer kNames would change what saved projects mean. The network mixer's
/// "Send this Group" picks from it (panel/mixer/SendGroup.lua has the same list). Fixed once released.
inline constexpr std::array<const char *, 52> kSoundNames = {
    "Off",      "Kick",     "Snare",    "Rim",      "Clap",     "Snap",     "Hi-Hat",   "Closed Hat", "Open Hat", "Ride",
    "Crash",    "Cymbal",   "Tom",      "Low Tom",  "Mid Tom",  "High Tom", "Shaker",   "Tambourine", "Cowbell",  "Conga",
    "Bongo",    "Clave",    "Woodblock", "Triangle", "Perc",    "Bass",     "Synth",    "Chord",      "Lead",     "Vocal",
    "FX",       "Loop",     "Sound 1",  "Sound 2",  "Sound 3",  "Sound 4",  "Sound 5",  "Sound 6",    "Sound 7",  "Sound 8",
    "Sound 9",  "Sound 10", "Sound 11", "Sound 12", "Sound 13", "Sound 14", "Sound 15", "Sound 16", "Snare Roll", "Tom Roll",
    "Organ",    "Guitar"};

/// All channel names in one row: kNames, then kSoundNames without "Off".
inline constexpr int kAllNames = static_cast<int>(kNames.size() + kSoundNames.size()) - 1;
constexpr const char *channelName(int index)
{
    const auto i = static_cast<size_t>(index);
    return i < kNames.size() ? kNames[i] : kSoundNames[i - kNames.size() + 1];
}

/// Names that aren't in the lists, such as "OpenHH Resonate 2", with indices from kAllNames on. All
/// Sends share them, so that two with the same name get numbers. They stay until the process ends.
class ExtraNames
{
public:
    /// Not real-time. The index of the name, or -1 when there is no room for more.
    static int add(const std::string &name);
    /// Real-time safe. For an index that add() returned.
    static const char *get(int index) { return names_[static_cast<size_t>(index - kAllNames)].load(std::memory_order_acquire); }
    static bool has(int index)
    {
        return index >= kAllNames && index < kAllNames + kMost && get(index);
    }

private:
    static constexpr int kMost = 4096;
    static std::array<std::atomic<const char *>, kMost> names_;
};
/// The text for any index, also one of ExtraNames. Real-time safe, and valid until the process ends.
inline const char *nameText(int index)
{
    return ExtraNames::has(index) ? ExtraNames::get(index) : channelName(index >= 0 && index < kAllNames ? index : 0);
}
/// The index for channelName(): the sound's name, or the one from kNames while that is Off.
constexpr int nameIndex(int name, int sound) { return sound > 0 ? static_cast<int>(kNames.size()) + sound - 1 : name; }

/// What a user sees. Append only: hosts may keep the number.
enum class Status { Off, Waiting, Sending, TempoDiffers, InUse };   // InUse: up to 0.3

/// Publishes a stereo stream as one Link Audio channel. All senders of the process share one Link
/// peer, "Maschine+", and each adds a channel to it. A worker thread per sender creates and destroys
/// its channel; the audio thread only reads a pointer, so it never allocates, locks or does I/O.
/// No socket exists while every sender is off.
class LinkSender
{
public:
    LinkSender();
    ~LinkSender();   // stops the worker
    LinkSender(const LinkSender &) = delete;
    LinkSender &operator=(const LinkSender &) = delete;

    /// Not real-time, and before start(). Without one, no colors are told.
    void setColors(std::shared_ptr<ColorTeller> colors) { colors_ = std::move(colors); }
    /// The same. Without one, no mute is known.
    void setBoard(std::shared_ptr<SendBoard> board) { board_ = std::move(board); }
    void start();   // not real-time. Starts the worker once; later calls do nothing
    void stop();    // not real-time. Ends the stream and joins the worker

    // Real-time safe
    /// An index of nameText(). A name that another sender has gets a number: "Drums 2".
    void setName(int index) { name_.store(index, std::memory_order_relaxed); }
    void setEnabled(bool on) { enabled_.store(on, std::memory_order_relaxed); }
    void setFormat(double rate, int maxFrames);   // while the host is not processing
    void setLatencySamples(uint32_t samples) { latency_.store(samples, std::memory_order_relaxed); }
    void noteHostContext(uint32_t flags, bool hasTempo, double tempo);
    int number() const { return number_.load(std::memory_order_relaxed); }   // 2 for "Drums 2", else 0
    int peers() const { return peers_.load(std::memory_order_relaxed); }
    int skipped() const { return skipped_.load(std::memory_order_relaxed); }   // blocks of the last minute
    double sessionTempo() const { return sessionTempo_.load(std::memory_order_relaxed); }   // 0 while off
    Status status() const { return status_.load(std::memory_order_relaxed); }
    bool muted() const { return muted_.load(std::memory_order_relaxed); }   // the sound is, so silence goes out
    void process(const float *left, const float *right, int frames, float gain);

private:
    struct Engine;
    void run();
    void report();
    void open(double tempo);
    void close();
    void rename();
    void updateStatus();

    void askMixer();

    std::shared_ptr<ColorTeller> colors_;
    std::shared_ptr<SendBoard> board_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool quit_ = false;

    std::atomic<bool> enabled_{false};
    std::atomic<Status> status_{Status::Off};
    std::atomic<bool> inProcess_{false};
    std::atomic<Engine *> engine_{nullptr};   // what the audio thread may use
    std::unique_ptr<Engine> owned_;           // worker thread only

    std::atomic<bool> muted_{false};
    std::atomic<float> peakLeft_{0.0f}, peakRight_{0.0f};   // of what went out since the worker looked
    float open_ = 1.0f;                                     // audio thread: 0 is muted
    std::atomic<double> rate_{48000.0};
    std::atomic<int> maxFrames_{1024};
    std::atomic<uint32_t> latency_{0};
    std::atomic<double> hostTempo_{0.0};
    std::atomic<uint32_t> contextFlags_{0};
    std::atomic<int> name_{0}, number_{0}, peers_{0}, skipped_{0};
    std::atomic<double> sessionTempo_{0.0};

    std::atomic<uint64_t> blocks_{0}, committed_{0}, idle_{0}, oversized_{0}, resets_{0};
    std::atomic<uint32_t> worstNanos_{0};
    std::atomic<int> lastFrames_{0};
};

} // namespace linksend
