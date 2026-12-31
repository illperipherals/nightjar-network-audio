// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nightjar {

struct Channel
{
    std::string peer, name;
    bool operator==(const Channel &) const = default;
    auto operator<=>(const Channel &) const = default;
    bool empty() const { return peer.empty() && name.empty(); }
};

/// Finds the Link Audio channels on the network and plays one of them.
class Receiver
{
public:
    enum class State { Searching, Connecting, Receiving };

    Receiver();
    ~Receiver();

    void update();      // every 50 ms or so, once there is a network
    void reconnect();   // after the address changed

    // The audio thread
    bool render(float *left, float *right, int frames, double rate, double micros);

    void choose(Channel channel);   // an empty one: whichever comes first
    Channel chosen() const;
    Channel playing() const;        // empty if there is none
    std::vector<Channel> channels() const;
    State state() const;
    void setDelay(int ms);
    int delay() const;

    struct Report
    {
        size_t peers;
        double tempo;
        uint32_t rate;
        int suggestedDelay;   // ms, 0 until known
        uint64_t packets, lost, missed, gaps, seeks, rejected, overflow;
        float fillMs, minFillMs, errorMs;   // minFillMs: since the last report, below 0 if nothing played
    };
    Report report();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nightjar
