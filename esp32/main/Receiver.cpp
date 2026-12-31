// SPDX-License-Identifier: GPL-2.0-or-later
#include "Receiver.h"

#include "Playout.h"
#include "Watch.h"

#include <ableton/LinkAudio.hpp>
#include <esp_log.h>
#include <esp_timer.h>

#include <algorithm>
#include <mutex>
#include <optional>

/// Link asserts that its atomics are free of locks. With external memory the compiler can't tell and asks this
/// function, which ESP-IDF 5.5 doesn't have. In internal memory they are; Receiver::Impl is there.
extern "C" bool __atomic_is_lock_free(size_t size, const volatile void *) { return size <= 4; }

namespace nightjar {

using linkreceive::Packet;
using linkreceive::Playout;

namespace {
constexpr double kQuantum = 4.0;
constexpr const char *kTag = "receiver";
constexpr int64_t kMs = 1000;

// receive() numbers the pieces of a buffer as if every buffer had as many. With one piece for the largest that
// Link can send, which is mono, that holds.
static_assert(ableton::link_audio::AudioBuffer::kMaxAudioBytes / sizeof(int16_t) <= Packet::kMaxFrames);
} // namespace

struct Receiver::Impl
{
    // ---- Link's thread
    void receive(const ableton::LinkAudioSource::BufferHandle &b, uint32_t stream)
    {
        const auto &info = b.info;
        received.fetch_add(1, std::memory_order_relaxed);
        if (info.numChannels < 1 || info.numChannels > 2 || info.numFrames == 0 || info.sampleRate < 8000
            || info.sampleRate > 96000) {
            rejected.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const auto session = link->captureAppSessionState();
        const auto beat = info.beginBeats(session, kQuantum);
        if (!beat) {   // from another session
            rejected.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const auto arrived = static_cast<double>(link->clock().micros().count());
        const auto micros = static_cast<double>(session.timeAtBeat(*beat, kQuantum).count());
        heardAt.store(static_cast<uint32_t>(arrived / 1e3), std::memory_order_relaxed);
        advisor.note((arrived - micros) / 1e3);
        const auto pieces = static_cast<uint64_t>((info.numFrames - 1) / Packet::kMaxFrames + 1);
        for (uint64_t k = 0; k < pieces; ++k) {
            Packet *p = playout.beginPush();
            if (!p)
                return;
            const size_t from = static_cast<size_t>(k) * Packet::kMaxFrames;
            const size_t frames = std::min<size_t>(info.numFrames - from, Packet::kMaxFrames);
            p->stream = stream;
            p->count = (info.count + 1) * pieces + k;
            p->micros = micros + 1e6 * static_cast<double>(from) / info.sampleRate;
            p->arrived = arrived;
            p->rate = info.sampleRate;
            p->frames = static_cast<int>(frames);
            const int16_t *in = b.samples + from * info.numChannels;
            for (size_t i = 0; i < frames; ++i) {
                p->samples[2 * i] = in[i * info.numChannels];
                p->samples[2 * i + 1] = in[i * info.numChannels + info.numChannels - 1];
            }
            playout.endPush();
        }
    }

    // ---- the thread that calls update()
    void subscribe(const ableton::ChannelId &id)
    {
        const uint32_t stream = ++streams;
        current = id;
        subscribedAt = esp_timer_get_time();
        receivedBefore = received.load();
        advisor.restart(static_cast<double>(subscribedAt) / 1e6);
        source.emplace(*link, id, [this, stream](ableton::LinkAudioSource::BufferHandle b) { receive(b, stream); });
    }

    /// Link sends the stop request of a dropped source up to 20 ms later, from its own thread. A new
    /// request for the same channel must not overtake it, or the stop ends it.
    void unsubscribe()
    {
        source.reset();
        current.reset();
        subscribeAfter = esp_timer_get_time() + 100 * kMs;
    }

    bool hearing() const
    {
        const auto now = static_cast<uint32_t>(static_cast<double>(esp_timer_get_time()) / 1e3);
        return received.load() != 0 && now - heardAt.load(std::memory_order_relaxed) < 1000;
    }

    // Before `link`: the callback must not outlive it. It is large, so it lands in the external memory. The rest
    // stays in the internal memory, which is faster, and the only one with true atomics.
    std::unique_ptr<Playout> playoutMemory = std::make_unique<Playout>();
    Playout &playout = *playoutMemory;
    linkshared::DelayAdvisor advisor;
    std::atomic<uint64_t> received{0}, rejected{0};
    std::atomic<uint32_t> heardAt{0};   // ms
    std::atomic<int> delay{150}, suggested{0};
    std::optional<ableton::LinkAudio> link;
    std::optional<ableton::LinkAudioSource> source;
    std::optional<ableton::ChannelId> current;
    uint32_t streams = 0;
    uint64_t receivedBefore = 0;
    int64_t subscribedAt = 0, subscribeAfter = 0, patience = 400 * kMs;

    mutable std::mutex mutex;   // the names, which the console reads and sets
    std::vector<Channel> list;
    Channel wanted, playing;
};

static_assert(sizeof(ableton::LinkAudio) < CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL - 2048, "Link must stay in the internal memory");
Receiver::Receiver() : impl_(std::make_unique<Impl>()) {}
Receiver::~Receiver() = default;

void Receiver::update()
{
    Impl &m = *impl_;
    if (!m.link) {
        m.link.emplace(120.0, "Nightjar S3");
        m.link->enable(true);
        m.link->enableLinkAudio(true);
    }
    const int64_t now = esp_timer_get_time();
    auto channels = m.link->channels();
    const auto nameOf = [](const auto &c) { return Channel{c.peerName, c.name}; };
    std::stable_sort(channels.begin(), channels.end(), [&](const auto &a, const auto &b) { return nameOf(a) < nameOf(b); });

    std::lock_guard<std::mutex> lock(m.mutex);
    m.list.clear();
    for (const auto &c : channels)
        m.list.push_back(nameOf(c));
    const auto fits = [&](const auto &c) { return m.wanted.empty() || nameOf(c) == m.wanted; };
    // Stay with the current channel while it exists and is still the one asked for.
    auto pick = std::find_if(channels.begin(), channels.end(), [&](const auto &c) { return m.current && c.id == *m.current && fits(c); });
    if (pick == channels.end())
        pick = std::find_if(channels.begin(), channels.end(), fits);

    if (pick == channels.end()) {
        if (m.source) {
            m.unsubscribe();
            ESP_LOGI(kTag, "channel gone, waiting for it");
        }
        m.playing = {};
        m.suggested = 0;
        return;
    }
    if (m.current && !(*m.current == pick->id))
        m.unsubscribe();
    if (!m.current) {
        if (now < m.subscribeAfter)
            return;
        if (m.playing != nameOf(*pick)) {
            m.patience = 400 * kMs;
            ESP_LOGI(kTag, "playing \"%s\" from \"%s\"", pick->name.c_str(), pick->peerName.c_str());
        }
        m.playing = nameOf(*pick);
        m.subscribe(pick->id);
    } else if (now - m.subscribedAt > m.patience) {
        // Nothing came: a request right after discovery can get lost, and Link repeats it only every 5 s.
        if (m.received.load() == m.receivedBefore) {
            m.patience = std::min<int64_t>(m.patience * 2, 5000 * kMs);
            m.unsubscribe();
        } else {
            m.receivedBefore = m.received.load();
            m.subscribedAt = now;
            m.patience = 2000 * kMs;
        }
    }
    if (m.hearing())   // on top of the network: what the filter needs, and a block
        m.suggested = m.advisor.update(static_cast<double>(now) / 1e6, Playout::kLeadMs + 15.0);
}

void Receiver::reconnect()
{
    Impl &m = *impl_;
    if (!m.link)
        return;
    m.unsubscribe();
    m.link->enable(false);
    m.link->enable(true);
}

bool Receiver::render(float *left, float *right, int frames, double rate, double micros)
{
    return impl_->playout.render(left, right, frames, rate, micros, 1e3 * impl_->delay.load(std::memory_order_relaxed), true);
}

void Receiver::choose(Channel channel)
{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->wanted = std::move(channel);
}

Channel Receiver::chosen() const
{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->wanted;
}

Channel Receiver::playing() const
{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->playing;
}

std::vector<Channel> Receiver::channels() const
{
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->list;
}

Receiver::State Receiver::state() const
{
    return playing().empty() ? State::Searching : impl_->hearing() ? State::Receiving : State::Connecting;
}

void Receiver::setDelay(int ms) { impl_->delay = ms; }
int Receiver::delay() const { return impl_->delay; }

Receiver::Report Receiver::report()
{
    Impl &m = *impl_;
    auto &s = m.playout.stats;
    const float low = s.minFillMs.exchange(1e9f);
    return {m.link ? m.link->numPeers() : 0, m.link ? m.link->captureAppSessionState().tempo() : 0.0, s.rate, m.suggested,
            s.packets, s.lost, s.missed, s.dropouts, s.seeks, m.rejected, m.playout.overflow(),
            s.fillMs, low > 1e8f ? -1.0f : low, s.errorMs};
}

} // namespace nightjar
