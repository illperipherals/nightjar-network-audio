// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkReceiver.h"
#include "Playout.h"
#include "../linkshared/Watch.h"

#include <ableton/LinkAudio.hpp>
#include <ableton/link/HostTimeFilter.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <pthread.h>

namespace linkreceive {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
constexpr double kQuantum = 4.0;
constexpr const char *kPeerName = "Maschine+ Receive";
constexpr const char *kOwnSender = "Maschine+";   // Nightjar Send: never picked automatically, it could feed back

// receive() numbers the pieces of a buffer as if every buffer had as many. With one piece for the largest that
// Link can send, which is mono, that holds.
static_assert(ableton::link_audio::AudioBuffer::kMaxAudioBytes / sizeof(int16_t) <= Packet::kMaxFrames);

double seconds(Clock::time_point t) { return std::chrono::duration<double>(t.time_since_epoch()).count(); }

void normalPriority()
{
    sched_param param{};
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &param);
}
} // namespace

struct LinkReceiver::Engine
{
    Engine(double bpm, std::atomic<uint64_t> &all) : allRejected(all), link(bpm, kPeerName) {}

    void subscribe(const ableton::ChannelId &id)
    {
        const uint32_t stream = ++streams;
        source.emplace(link, id, [this, stream](ableton::LinkAudioSource::BufferHandle b) { receive(b, stream); });
        current = id;
        subscribedAt = Clock::now();
        packetsAtSubscribe = received.load();
        advisor.restart(seconds(subscribedAt));
    }

    /// Link sends the stop request of a dropped source up to 20 ms later, from its own
    /// thread. A new request for the same channel must not overtake it, or the stop ends it.
    void unsubscribe()
    {
        source.reset();
        current.reset();
        subscribeAfter = Clock::now() + 100ms;
    }

    // Link's thread
    void reject()
    {
        allRejected.fetch_add(1, std::memory_order_relaxed);
    }
    void receive(const ableton::LinkAudioSource::BufferHandle &b, uint32_t stream)
    {
        received.fetch_add(1, std::memory_order_relaxed);
        const auto &info = b.info;
        if (info.numChannels < 1 || info.numChannels > 2 || info.numFrames == 0 || info.sampleRate < 8000
            || info.sampleRate > 192000) {
            reject();
            return;
        }
        const auto state = link.captureAppSessionState();
        const auto beat = info.beginBeats(state, kQuantum);
        if (!beat) {
            reject();   // from another session
            return;
        }
        usable.fetch_add(1, std::memory_order_relaxed);
        const double micros = static_cast<double>(state.timeAtBeat(*beat, kQuantum).count());
        const double arrived = static_cast<double>(link.clock().micros().count());
        advisor.note((arrived - micros) / 1e3);
        // The playout wants consecutive counts, and a large buffer takes several packets.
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

    Playout playout;   // before `link`: the callback must not outlive it
    std::atomic<uint64_t> received{0}, usable{0};
    std::atomic<uint64_t> &allRejected;
    std::atomic<bool> play{true};
    linkshared::DelayAdvisor advisor;
    ableton::LinkAudio link;

    // Worker thread only
    std::optional<ableton::LinkAudioSource> source;
    std::optional<ableton::ChannelId> current;
    uint32_t streams = 0;
    uint64_t packetsAtSubscribe = 0;
    Clock::time_point openedAt = Clock::now(), subscribedAt, subscribeAfter;
    std::chrono::milliseconds patience{400};
    bool lasting = true;   // the same channel is there all the time since this peer was opened
    ChannelName playing;
    bool found = false;   // the channel asked for exists
    ChannelName target;   // and its name
    Clock::time_point foundAt{};   // since when, without a break
    linkshared::TempoWatch tempo;
    uint64_t usableSeen = 0, troubleSeen = 0, lostSeen = 0, gapsSeen = 0, leftOutSeen = 0;
    linkshared::MinuteCount lostCount, gapCount, leftOutCount;
    Clock::time_point heardAt{}, startedAt{}, troubleAt{};

    // Audio thread only
    ableton::link::HostTimeFilter<ableton::LinkAudio::Clock> filter;
    double sampleTime = 0.0;
    int64_t lastMicros = 0;
};

LinkReceiver::LinkReceiver() = default;
LinkReceiver::~LinkReceiver() { stop(); }

void LinkReceiver::start()
{
    if (worker_.joinable())
        return;
    quit_ = false;
    worker_ = std::thread([this] { run(); });
}

void LinkReceiver::stop()
{
    if (!worker_.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    worker_.join();
}

bool LinkReceiver::known(const ChannelName &name) const
{
    return std::find(list_.begin(), list_.end(), name) != list_.end();
}

ChannelName LinkReceiver::meaning(int slot) const
{
    if (slot <= 0)
        return {};
    if (slot == pinnedSlot_)
        return pinned_;
    const bool extra = !remembered_.empty() && !known(remembered_);
    const size_t at = static_cast<size_t>(slot) % (list_.size() + (extra ? 1 : 0) + 1);
    return at == 0 ? ChannelName{} : at <= list_.size() ? list_[at - 1] : remembered_;
}

std::string LinkReceiver::slotText(int slot) const
{
    std::lock_guard<std::mutex> lock(names_);
    const ChannelName name = meaning(slot);
    if (name.empty())
        return "Auto";
    return (listed_ && !known(name) ? "Offline: " : "") + name.channel + " - " + name.peer;   // Maschine takes "(...)" for a unit
}

ChannelName LinkReceiver::pinned() const
{
    std::lock_guard<std::mutex> lock(names_);
    return pinned_;
}

void LinkReceiver::pin(int slot, ChannelName name)
{
    std::lock_guard<std::mutex> lock(names_);
    pinnedSlot_ = slot;
    pinned_ = slot > 0 ? std::move(name) : ChannelName{};
    if (!pinned_.empty())
        remembered_ = pinned_;
}

/// Fixes what a newly chosen slot stands for, as it was shown when it was chosen.
ChannelName LinkReceiver::settleSlot()
{
    std::lock_guard<std::mutex> lock(names_);
    if (const int slot = slot_.load(std::memory_order_relaxed); slot != pinnedSlot_) {
        pinned_ = meaning(slot);
        pinnedSlot_ = slot;
        if (!pinned_.empty())
            remembered_ = pinned_;
    }
    return pinned_;
}

bool LinkReceiver::process(float *left, float *right, int frames, double delaySeconds, Align align)
{
    const auto begin = Clock::now();
    bool sounded = false;
    clock_ = {};
    inProcess_.store(true, std::memory_order_seq_cst);
    if (Engine *e = engine_.load(std::memory_order_seq_cst)) {
        blocks_.fetch_add(1, std::memory_order_relaxed);
        lastFrames_.store(frames, std::memory_order_relaxed);
        const double rate = rate_.load(std::memory_order_relaxed);
        const int64_t now = e->link.clock().micros().count();
        if (e->lastMicros != 0 && now - e->lastMicros > 100000) {
            e->filter.reset();
            e->sampleTime = 0.0;
            resets_.fetch_add(1, std::memory_order_relaxed);
        }
        e->lastMicros = now;
        const double heard = static_cast<double>(e->filter.sampleTimeToHostTime(e->sampleTime).count())
                             + 1e6 * latency_.load(std::memory_order_relaxed) / rate;
        e->sampleTime += frames;
        if (align != Align::Time) {
            // Late by whole beats, so that a received loop falls into place with the local pattern.
            const double unit = 60.0 / e->link.captureAudioSessionState().tempo() * (align == Align::Bar ? kQuantum : 1.0);
            delaySeconds = unit * std::max(1.0, std::ceil(delaySeconds / unit - 1e-9));
        }
        const auto session = e->link.captureAudioSessionState();
        clock_.locked = true;
        clock_.tempo = session.tempo();
        clock_.beat = session.beatAtTime(std::chrono::microseconds(std::llround(heard)), kQuantum);
        clock_.delayBeats = delaySeconds * clock_.tempo / 60.0;
        sounded = e->playout.render(left, right, frames, rate, heard, 1e6 * delaySeconds,
                                    e->play.load(std::memory_order_relaxed));
    } else {
        std::fill_n(left, frames, 0.0f);
        std::fill_n(right, frames, 0.0f);
    }
    inProcess_.store(false, std::memory_order_seq_cst);
    const auto spent = static_cast<uint32_t>(
        std::min<int64_t>(std::chrono::nanoseconds(Clock::now() - begin).count(), 0xffffffff));
    if (spent > worstNanos_.load(std::memory_order_relaxed))
        worstNanos_.store(spent, std::memory_order_relaxed);
    return sounded;
}

bool LinkReceiver::perform(float *left, float *right, int frames, int bars, bool heard, const Catch::Event *events, int count)
{
    Catch *memory = catch_.load(std::memory_order_acquire);
    if (!memory)
        return heard;
    if (!enabled_.load(std::memory_order_relaxed)) {
        memory->reset();
        count = 0;
    }
    return memory->process(left, right, frames, rate_.load(std::memory_order_relaxed), clock_, bars, heard, events, count);
}

KeepStatus LinkReceiver::keepStatus() const
{
    const Catch *memory = caught();
    const int number = memory ? memory->keeping() : 0;
    if (number == 0)
        return KeepStatus::None;
    return keptNumber_.load(std::memory_order_acquire) == number ? keptStatus_.load(std::memory_order_relaxed)
                                                                 : KeepStatus::Saving;
}

/// Writes the loop that Catch lends, if any. The card may take half a second: only this worker waits for it.
void LinkReceiver::saveLoop()
{
    const Catch::Lent *lent = memory_ ? memory_->lent() : nullptr;
    if (!lent)
        return;
    const int number = lent->number;
    KeepStatus status = KeepStatus::CannotWrite;
    try {
        LoopFile file;
        const int16_t *begin = lent->samples, *first = begin + 2 * lent->first, *end = begin + 2 * lent->length;
        file.samples.reserve(static_cast<size_t>(end - begin));
        file.samples.assign(first, end);
        file.samples.insert(file.samples.end(), begin, first);
        file.bars = lent->bars;
        file.tempo = lent->tempo;
        file.rate = lent->rate;
        file.name = heardFrom_.channel;
        file.from = heardFrom_.peer;
        memory_->giveBack();
        lent = nullptr;
        status = file.write(loopFolder_);
        fprintf(stderr, "NightjarReceive: kept a loop of %d bars at %.2f BPM, status %d\n", file.bars, file.tempo,
                static_cast<int>(status));
    } catch (const std::exception &error) {
        if (lent)
            memory_->giveBack();
        fprintf(stderr, "NightjarReceive: loop not kept: %s\n", error.what());
    }
    keptStatus_.store(status, std::memory_order_relaxed);
    keptNumber_.store(number, std::memory_order_release);
}

void LinkReceiver::open(double tempo)
{
    if (!memory_) {
        memory_ = std::make_unique<Catch>();
        catch_.store(memory_.get(), std::memory_order_release);
    }
    owned_ = std::make_unique<Engine>(tempo, rejected_);
    owned_->link.callOnLinkThread([] { normalPriority(); });
    owned_->link.enable(true);
    owned_->link.enableLinkAudio(true);
    blocks_ = 0;
    resets_ = 0;
    engine_.store(owned_.get(), std::memory_order_seq_cst);
    fprintf(stderr, "NightjarReceive: open\n");
}

void LinkReceiver::close()
{
    if (!owned_)
        return;
    owned_->play.store(false);
    std::this_thread::sleep_for(30ms);   // the fade to silence
    engine_.store(nullptr, std::memory_order_seq_cst);
    while (inProcess_.load(std::memory_order_seq_cst))
        std::this_thread::sleep_for(1ms);
    owned_->source.reset();
    owned_->link.enableLinkAudio(false);
    owned_->link.enable(false);
    owned_.reset();
    {
        std::lock_guard<std::mutex> lock(names_);
        list_.clear();
        listed_ = false;
    }
    for (auto *value : {&suggested_, &peers_, &lost_, &gaps_, &leftOut_, &streamRate_})
        value->store(0, std::memory_order_relaxed);
    reserve_.store(-1, std::memory_order_relaxed);
    sessionTempo_.store(0.0, std::memory_order_relaxed);
    fprintf(stderr, "NightjarReceive: closed\n");
}

void LinkReceiver::choose(const ChannelName &wanted)
{
    Engine &e = *owned_;
    auto channels = e.link.channels();
    const auto nameOf = [](const auto &c) { return ChannelName{c.peerName, c.name}; };
    std::stable_sort(channels.begin(), channels.end(),
                     [&](const auto &a, const auto &b) { return nameOf(a) < nameOf(b); });
    {
        std::lock_guard<std::mutex> lock(names_);
        list_.clear();
        for (const auto &c : channels)
            list_.push_back(nameOf(c));
        listed_ = Clock::now() - e.openedAt > 3s;
    }

    const auto find = [&](auto &&fits) {
        auto it = std::find_if(channels.begin(), channels.end(), fits);
        return it == channels.end() ? nullptr : &*it;
    };
    const auto fits = [&](const auto &c) { return !wanted.empty() ? nameOf(c) == wanted : c.peerName != kOwnSender; };
    // Stay with the current channel while it exists and is still the one asked for.
    auto *pick = e.current ? find([&](const auto &c) { return c.id == *e.current && fits(c); }) : nullptr;
    if (!pick)
        pick = find(fits);

    if (pick && (!e.found || !(e.target == nameOf(*pick)))) {
        if (!e.target.empty())
            e.lasting = false;
        e.target = nameOf(*pick);
        e.foundAt = Clock::now();
    } else if (!pick && (e.found || Clock::now() - e.openedAt > 10s)) {
        e.lasting = false;
    }
    e.found = pick != nullptr;
    if (!pick) {
        if (e.source) {
            e.unsubscribe();
            fprintf(stderr, "NightjarReceive: channel gone, waiting\n");
        }
        return;
    }
    if (e.current && !(*e.current == pick->id))
        e.unsubscribe();
    if (!e.current) {
        if (Clock::now() < e.subscribeAfter)
            return;
        if (!(e.playing == nameOf(*pick)))
            e.patience = 400ms;
        e.playing = nameOf(*pick);
        heardFrom_ = e.playing;
        e.subscribe(pick->id);
        fprintf(stderr, "NightjarReceive: subscribed to \"%s\" from \"%s\"\n", pick->name.c_str(), pick->peerName.c_str());
    } else if (Clock::now() - e.subscribedAt > e.patience) {
        // Nothing came: a request right after discovery can get lost, and Link repeats it only every 5 s.
        if (e.received.load() == e.packetsAtSubscribe) {
            e.patience = std::min<std::chrono::milliseconds>(e.patience * 2, 5000ms);
            e.unsubscribe();
            reconnects_.fetch_add(1, std::memory_order_relaxed);
        } else {
            e.packetsAtSubscribe = e.received.load();
            e.subscribedAt = Clock::now();
            e.patience = 2000ms;
        }
    }
}

void LinkReceiver::updateStatus()
{
    Engine &e = *owned_;
    const auto now = Clock::now();
    const uint64_t usable = e.usable.load();
    if (usable != e.usableSeen) {
        if (now - e.heardAt > 1s)
            e.startedAt = now;
        e.heardAt = now;
        e.usableSeen = usable;
    }
    const uint64_t trouble = e.playout.stats.dropouts.load() + e.playout.stats.late.load();
    if (trouble != e.troubleSeen) {
        e.troubleSeen = trouble;
        if (now - e.startedAt > 2s)   // joining a stream is not a gap
            e.troubleAt = now;
    }
    const bool differs = e.tempo.update(hostTempo_.load(), e.link.captureAppSessionState().tempo(), e.link.numPeers() > 0,
                                        seconds(now));
    // On top of the network: the host's own latency, the block that is being played, and the filter.
    const double extra = 1e3 * (latency_.load() + lastFrames_.load()) / rate_.load() + Playout::kLeadMs;
    if (e.current && now - e.heardAt < 1s)
        suggested_.store(e.advisor.update(seconds(now), extra), std::memory_order_relaxed);
    else if (!e.current)
        suggested_.store(0, std::memory_order_relaxed);
    Status status = Status::Receiving;
    if (!e.found)
        status = Status::Searching;
    else if (now - e.heardAt > 1s)
        status = Status::Connecting;
    else if (now - e.troubleAt < 3s)
        status = Status::Gaps;   // held, so that a short gap can be read
    else if (differs)
        status = Status::TempoDiffers;
    status_.store(status, std::memory_order_relaxed);
}

void LinkReceiver::updateDetails()   // once a second
{
    Engine &e = *owned_;
    auto &s = e.playout.stats;
    const double now = seconds(Clock::now());
    const bool playing = e.current && Clock::now() - e.heardAt < 1s;
    // Packets that never came in time. Sent twice or from an older stream doesn't count, nor one that came late but in time
    const uint64_t lost = s.missed.load(), gaps = s.dropouts.load();
    lost_.store(e.lostCount.update(now, lost - e.lostSeen), std::memory_order_relaxed);
    gaps_.store(e.gapCount.update(now, gaps - e.gapsSeen), std::memory_order_relaxed);
    e.lostSeen = lost;
    e.gapsSeen = gaps;
    const uint64_t leftOut = s.leftOutMicros.load() / 1000;
    leftOut_.store(e.leftOutCount.update(now, leftOut - e.leftOutSeen), std::memory_order_relaxed);
    e.leftOutSeen = leftOut;
    const float low = s.minFillMs.load();
    reserve_.store(playing && low < 1e8f ? std::max(0, static_cast<int>(low)) : -1, std::memory_order_relaxed);
    streamRate_.store(playing ? static_cast<int>(s.rate.load()) : 0, std::memory_order_relaxed);
    peers_.store(static_cast<int>(e.link.numPeers()), std::memory_order_relaxed);
    sessionTempo_.store(e.link.captureAppSessionState().tempo(), std::memory_order_relaxed);
}

void LinkReceiver::report()
{
    auto &s = owned_->playout.stats;
    const float low = s.minFillMs.exchange(1e9f);
    fprintf(stderr,
            "NightjarReceive: peers=%zu linkTempo=%.3f hostTempo=%.3f rate=%u>%.0f frames=%d latency=%u blocks=%llu "
            "packets=%llu lost=%llu late=%llu reordered=%llu recovered=%llu missed=%llu leftout_ms=%llu rejected=%llu overflow=%llu dropouts=%llu "
            "seeks=%llu resets=%u fill_ms=%.1f minfill_ms=%.1f error_us=%.0f reconnects=%d peer_resets=%d suggest=%d "
            "worst_us=%.1f\n",
            owned_->link.numPeers(), owned_->link.captureAppSessionState().tempo(), hostTempo_.load(), s.rate.load(),
            rate_.load(), lastFrames_.load(), latency_.load(), static_cast<unsigned long long>(blocks_.load()),
            static_cast<unsigned long long>(s.packets.load()), static_cast<unsigned long long>(s.lost.load()),
            static_cast<unsigned long long>(s.late.load()), static_cast<unsigned long long>(s.reordered.load()), static_cast<unsigned long long>(s.recovered.load()),
            static_cast<unsigned long long>(s.missed.load()),
            static_cast<unsigned long long>(s.leftOutMicros.load() / 1000), static_cast<unsigned long long>(rejected_.load()),
            static_cast<unsigned long long>(owned_->playout.overflow()),
            static_cast<unsigned long long>(s.dropouts.load()), static_cast<unsigned long long>(s.seeks.load()),
            resets_.load(), static_cast<double>(s.fillMs.load()), low > 1e8f ? -1.0 : static_cast<double>(low),
            1e3 * static_cast<double>(s.errorMs.load()), reconnects_.load(), peerResets_.load(), suggested_.load(), worstNanos_.exchange(0) / 1000.0);
}

void LinkReceiver::run()
{
    normalPriority();
    pthread_setname_np(pthread_self(), "nightjar-recv");
    bool refused = false, missing = false;   // missing: no usable audio though the channel is there, also from a new peer
    int tempoWait = 0;
    auto nextReport = Clock::now();

    std::unique_lock<std::mutex> lock(mutex_);
    while (!quit_) {
        lock.unlock();
        try {
            saveLoop();
            const ChannelName wanted = settleSlot();   // also while off, as it is shown then too
            if (!enabled_.load(std::memory_order_relaxed)) {
                close();
                status_.store(Status::Off, std::memory_order_relaxed);
                refused = missing = false;
                tempoWait = 0;
            } else if (!owned_) {
                const double tempo = hostTempo_.load(std::memory_order_relaxed);
                if (!refused && (tempo > 0.0 || ++tempoWait >= 20)) {
                    status_.store(Status::Searching, std::memory_order_relaxed);
                    open(tempo > 0.0 ? tempo : 120.0);
                    nextReport = Clock::now() + 1s;
                }
            } else {
                choose(wanted);
                updateStatus();
                if (Clock::now() >= nextReport) {
                    updateDetails();   // before the report, which starts a new minimum
                    report();
                    nextReport += 1s;
                }
                // After a change of this device's address the sender can go on sending to the old
                // one. A new peer, with a new id, is not mixed up with the old one. A channel that comes
                // back, or another one, has the whole wait to itself, whatever was heard before.
                const auto now = Clock::now();
                if (now - owned_->heardAt < 1s || !owned_->lasting)
                    missing = false;
                const auto since = std::max(owned_->heardAt, owned_->foundAt);
                if (owned_->current && now - since > (missing ? waits.next : waits.first)) {
                    fprintf(stderr, "NightjarReceive: no usable audio, connecting afresh\n");
                    missing = true;
                    peerResets_.fetch_add(1, std::memory_order_relaxed);
                    close();   // and open again in the next round
                }
            }
        } catch (const std::exception &error) {
            if (!refused)
                fprintf(stderr, "NightjarReceive: %s\n", error.what());
            if (!owned_)
                status_.store(Status::Off, std::memory_order_relaxed);
            refused = true;   // until it is switched off and on again
        }
        lock.lock();
        wake_.wait_for(lock, 50ms, [this] { return quit_; });
    }
    lock.unlock();
    saveLoop();
    close();
    status_.store(Status::Off, std::memory_order_relaxed);
}

} // namespace linkreceive
