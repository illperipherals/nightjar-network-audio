// SPDX-License-Identifier: GPL-2.0-or-later
// Tells the network which color a channel's sound has on the Maschine+, because Link Audio carries only
// names. The network mixer writes the colors to a file, as a plug-in doesn't know its sound. A script
// in Live (live/Nightjar) listens and gives them to the tracks.
#pragma once

#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace linksend {

using SoundColors = std::map<std::string, std::string, std::less<>>;   // channel name: "RRGGBB"

/// The file has a line "RRGGBB name" for each channel, and "end" as the last one. Nothing if it is
/// anything else, such as half written.
SoundColors parseSoundColors(std::string_view file);

/// "NIGHTJAR1 RRGGBB name"
std::string colorMessage(const std::string &color, const std::string &name);

/// One for all Sends, each of which tells its own channel. Not real-time: for their worker threads.
class ColorTeller
{
public:
    static constexpr int kPort = 47852;
    static constexpr auto kEvery = std::chrono::seconds(2);

    explicit ColorTeller(std::string file) : file_(std::move(file)) {}
    ~ColorTeller();
    ColorTeller(const ColorTeller &) = delete;
    ColorTeller &operator=(const ColorTeller &) = delete;

    /// Sends the channel's color, if it has one, to every network that this device is on.
    void tell(const std::string &name);

private:
    void read();

    const std::string file_;
    std::mutex mutex_;
    std::chrono::steady_clock::time_point readAt_{};
    SoundColors colors_;
    int socket_ = -1;
};

} // namespace linksend
