// SPDX-License-Identifier: GPL-2.0-or-later
// What the Sends and the network mixer's script tell each other. A plug-in doesn't know its sound, so it can't see
// that the sound is muted, and a script can't see what a Send sends. They talk through two files in memory (/tmp).
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

namespace linksend {

/// From the script: "nightjar 1 <count>", "levels" while the mixer shows, "muted <channel>" for each, and "end".
/// The count changes with every writing, so that a file whose writer is gone can be told from a fresh one.
struct MixerWord
{
    bool valid = false, levels = false;
    std::string count;
    std::set<std::string, std::less<>> muted;
};

inline MixerWord parseMixerWord(std::string_view file)
{
    constexpr std::string_view kHead = "nightjar 1 ", kMuted = "muted ";
    MixerWord word;
    for (bool first = true;; first = false) {
        const size_t end = file.find('\n');
        if (end == file.npos)
            return {};
        const std::string_view line = file.substr(0, end);
        file.remove_prefix(end + 1);
        if (first) {
            if (!line.starts_with(kHead))
                return {};
            word.count = line.substr(kHead.size());
        } else if (line == "end") {
            word.valid = true;
            return word;
        } else if (line == "levels") {
            word.levels = true;
        } else if (line.starts_with(kMuted)) {
            word.muted.emplace(line.substr(kMuted.size()));
        } else {
            return {};
        }
    }
}

/// One for all Sends. Not real-time: for their worker threads, which come by about every 50 ms.
class SendBoard
{
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto kEvery = std::chrono::milliseconds(40);
    /// The script repeats itself every second while something is muted. Maschine can be busy for long, such as when it
    /// loads a project, and a mute must hold meanwhile. But without the script no Send may stay silent for good.
    static constexpr auto kForget = std::chrono::seconds(30);

    /// `in` is the script's file, `out` the one for it. Empty names: nothing happens.
    SendBoard(std::string in, std::string out) : in_(std::move(in)), out_(std::move(out)) {}
    SendBoard(const SendBoard &) = delete;
    SendBoard &operator=(const SendBoard &) = delete;

    /// Whether the channel's sound is muted. The peaks are those that went out since the last call, 1 is full scale.
    bool tell(const std::string &name, float left, float right, Clock::time_point now = Clock::now())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto &level = levels_[name];
        level.left = std::max(level.left, left);
        level.right = std::max(level.right, right);
        level.at = now;
        if (!in_.empty() && (at_ == Clock::time_point{} || now - at_ >= kEvery)) {
            at_ = now;
            read(now);
            if (word_.levels)
                write();
            std::erase_if(levels_, [&](const auto &l) { return now - l.second.at > std::chrono::seconds(1); });
            for (auto &l : levels_)
                l.second.left = l.second.right = 0.0f;
        }
        return word_.muted.contains(name);
    }

private:
    struct Level { float left = 0.0f, right = 0.0f; Clock::time_point at{}; };

    void read(Clock::time_point now)
    {
        std::string bytes;
        if (std::FILE *file = std::fopen(in_.c_str(), "rb")) {
            bytes.resize(65536);
            bytes.resize(std::fread(bytes.data(), 1, bytes.size(), file));
            std::fclose(file);
        }
        MixerWord word = parseMixerWord(bytes);
        if (word.valid && word.count != word_.count) {
            word_ = std::move(word);
            heardAt_ = now;
        } else if (now - heardAt_ > kForget) {
            word_.muted.clear();
            word_.levels = false;
        }
    }

    /// "<count>", then "<left> <right> <channel>" in tenths of a dB below full scale, and "end"
    void write()
    {
        const auto tenths = [](float peak) { return peak <= 0.0001f ? 999 : std::max(0, static_cast<int>(std::lround(-200.0f * std::log10(peak)))); };
        std::string text = std::to_string(++written_) + "\n";
        for (const auto &[name, level] : levels_)
            text += std::to_string(tenths(level.left)) + " " + std::to_string(tenths(level.right)) + " " + name + "\n";
        text += "end\n";
        const std::string fresh = out_ + ".new";
        std::FILE *file = std::fopen(fresh.c_str(), "wb");
        if (!file)
            return;
        const bool whole = std::fwrite(text.data(), 1, text.size(), file) == text.size();
        if (std::fclose(file) == 0 && whole)
            std::rename(fresh.c_str(), out_.c_str());
    }

    const std::string in_, out_;
    std::mutex mutex_;
    MixerWord word_;
    std::map<std::string, Level> levels_;
    Clock::time_point at_{}, heardAt_{};
    unsigned written_ = 0;
};

} // namespace linksend
