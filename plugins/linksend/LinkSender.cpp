// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkSender.h"
#include "../linkshared/Watch.h"

#include <ableton/LinkAudio.hpp>
#include <ableton/link/HostTimeFilter.hpp>
#include <ableton/util/FloatIntConversion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <string>
#include <vector>

namespace linksend {

using namespace std::chrono_literals;

std::array<std::atomic<const char *>, ExtraNames::kMost> ExtraNames::names_{};

int ExtraNames::add(const std::string &name)
{
    static auto *gate = new std::mutex;   // never destroyed: a host may unload the plug-in at the end of the process
    std::lock_guard<std::mutex> lock(*gate);
    for (size_t i = 0; i < names_.size(); ++i) {
        const char *text = names_[i].load(std::memory_order_relaxed);
        if (!text)
            names_[i].store(strdup(name.c_str()), std::memory_order_release);
        if (!text || name == text)
            return kAllNames + static_cast<int>(i);
    }
    return -1;
}

namespace {
constexpr double kQuantum = 4.0;
constexpr const char *kPeerName = "Maschine+";

uint64_t nanos()
{
    return static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

void normalPriority()
{
    // Threads inherit the scheduling of their creator, which in Maschine may be real-time.
    sched_param param{};
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &param);
}

/// The Link peer that all senders of the process share. One for each would be a tempo participant
/// and a network thread each, and show "Maschine+" several times.
struct Peer
{
    explicit Peer(double bpm) : link(bpm, kPeerName)
    {
        link.callOnLinkThread([] { normalPriority(); });
        link.enable(true);
        link.enableLinkAudio(true);
    }
    ~Peer()
    {
        link.enableLinkAudio(false);
        link.enable(false);
    }
    ableton::LinkAudio link;
    /// Link allows one audio thread to read the session, and Maschine runs sounds on several.
    std::atomic_flag reading = ATOMIC_FLAG_INIT;
};

std::mutex gMutex;                       // never taken on an audio thread
std::weak_ptr<Peer> gPeer;               // with gMutex held
struct Taken
{
    int index, number;   // of nameText(); 0 for "Drums", 2 for "Drums 2"
    bool operator==(const Taken &) const = default;
};
std::vector<Taken> gTaken;               // the channel names in use, with gMutex held

/// A project that opens starts its senders before the host ends those of the one before, which still
/// have the names. So for this long a new sender may move up to a name that has become free. After
/// that it keeps its name: others may listen to it.
constexpr auto kSettle = 5s;

bool isTaken(const Taken &name) { return std::find(gTaken.begin(), gTaken.end(), name) != gTaken.end(); }

std::string text(const Taken &name)
{
    const std::string base = nameText(name.index);
    return name.number == 0 ? base : base + " " + std::to_string(name.number);
}

/// The name itself, or the first free "name 2", "name 3", ... while another sender has it.
Taken takeName(int index)
{
    Taken name{index, 0};
    while (isTaken(name))
        name.number = std::max(name.number + 1, 2);
    gTaken.push_back(name);
    return name;
}

void giveBack(const Taken &name)
{
    if (auto it = std::find(gTaken.begin(), gTaken.end(), name); it != gTaken.end())
        gTaken.erase(it);
}

/// Where a sender belongs once the old ones are gone: behind those before it, so the order stays.
Taken settled(const Taken &name)
{
    const auto before = std::count_if(gTaken.begin(), gTaken.end(), [&](const Taken &other) {
        return other.index == name.index && other.number < name.number; });
    return {name.index, before == 0 ? 0 : static_cast<int>(before) + 1};
}
} // namespace

struct LinkSender::Engine
{
    Engine(std::shared_ptr<Peer> p, std::string n, size_t maxSamples)
        : peer(std::move(p)), name(std::move(n)), sink(peer->link, name, maxSamples),
          session(peer->link.captureAppSessionState())
    {
    }
    std::shared_ptr<Peer> peer;
    std::string name;   // worker thread only
    ableton::LinkAudioSink sink;
    // Audio thread only
    ableton::LinkAudio::SessionState session;   // as last read
    ableton::link::HostTimeFilter<ableton::LinkAudio::Clock> filter;
    double sampleTime = 0.0;
    int64_t lastMicros = 0;
    // Worker thread only
    linkshared::TempoWatch tempo;
    uint64_t committedSeen = 0, skippedSeen = 0;
    std::chrono::steady_clock::time_point sentAt{};
    Taken taken{};
    std::chrono::steady_clock::time_point settleUntil{};
    linkshared::MinuteCount skips;
};

LinkSender::LinkSender() = default;
LinkSender::~LinkSender() { stop(); }

void LinkSender::start()
{
    if (worker_.joinable())
        return;
    quit_ = false;
    worker_ = std::thread([this] { run(); });
}

void LinkSender::stop()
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

void LinkSender::setFormat(double rate, int maxFrames)
{
    rate_.store(rate, std::memory_order_relaxed);
    maxFrames_.store(std::max(maxFrames, 1), std::memory_order_relaxed);
}

void LinkSender::noteHostContext(uint32_t flags, bool hasTempo, double tempo)
{
    contextFlags_.store(flags, std::memory_order_relaxed);
    if (hasTempo)
        hostTempo_.store(tempo, std::memory_order_relaxed);
}

void LinkSender::process(const float *left, const float *right, int frames, float gain)
{
    const uint64_t begin = nanos();
    inProcess_.store(true, std::memory_order_seq_cst);
    if (Engine *e = engine_.load(std::memory_order_seq_cst)) {
        blocks_.fetch_add(1, std::memory_order_relaxed);
        lastFrames_.store(frames, std::memory_order_relaxed);
        const double rate = rate_.load(std::memory_order_relaxed);
        // After a pause of the host the old points would bend the regression: start over.
        const int64_t now = e->peer->link.clock().micros().count();
        if (e->lastMicros != 0 && now - e->lastMicros > 100000) {
            e->filter.reset();
            e->sampleTime = 0.0;
            resets_.fetch_add(1, std::memory_order_relaxed);
        }
        e->lastMicros = now;
        const auto hostTime = e->filter.sampleTimeToHostTime(e->sampleTime)
                              + std::chrono::microseconds(llround(1e6 * latency_.load(std::memory_order_relaxed) / rate));
        e->sampleTime += frames;

        // A mute comes and goes within 5 ms, so that it doesn't click
        const float from = open_, to = muted_.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
        const float step = static_cast<float>(1.0 / (0.005 * rate));
        const auto openAt = [&](int i) {
            const float moved = step * static_cast<float>(i + 1);
            return to > from ? std::min(to, from + moved) : std::max(to, from - moved);
        };
        float peakLeft = 0.0f, peakRight = 0.0f;
        for (int i = 0; i < frames; ++i) {
            const float open = openAt(i);
            peakLeft = std::max(peakLeft, std::fabs(left[i]) * open);
            peakRight = std::max(peakRight, std::fabs(right[i]) * open);
        }
        open_ = frames > 0 ? openAt(frames - 1) : from;
        // The worker may take them at this moment: then one block is missing from a meter
        peakLeft_.store(std::max(peakLeft_.load(std::memory_order_relaxed), peakLeft * gain), std::memory_order_relaxed);
        peakRight_.store(std::max(peakRight_.load(std::memory_order_relaxed), peakRight * gain), std::memory_order_relaxed);

        ableton::LinkAudioSink::BufferHandle buffer(e->sink);
        const size_t samples = static_cast<size_t>(frames) * 2;
        if (!buffer) {
            idle_.fetch_add(1, std::memory_order_relaxed);
        } else if (buffer.maxNumSamples < samples) {
            e->sink.requestMaxNumSamples(samples);
            oversized_.fetch_add(1, std::memory_order_relaxed);
        } else {
            for (int i = 0; i < frames; ++i) {
                buffer.samples[2 * i] = ableton::util::floatToInt16(left[i] * gain * openAt(i));
                buffer.samples[2 * i + 1] = ableton::util::floatToInt16(right[i] * gain * openAt(i));
            }
            // While another audio thread reads it, the state of the last block is good enough.
            if (!e->peer->reading.test_and_set(std::memory_order_acquire)) {
                e->session = e->peer->link.captureAudioSessionState();
                e->peer->reading.clear(std::memory_order_release);
            }
            const auto &state = e->session;
            if (buffer.commit(state, state.beatAtTime(hostTime, kQuantum), kQuantum, static_cast<size_t>(frames), 2,
                              static_cast<uint32_t>(rate)))
                committed_.fetch_add(1, std::memory_order_relaxed);
        }
    }
    inProcess_.store(false, std::memory_order_seq_cst);
    const auto spent = static_cast<uint32_t>(std::min<uint64_t>(nanos() - begin, 0xffffffffu));
    if (spent > worstNanos_.load(std::memory_order_relaxed))
        worstNanos_.store(spent, std::memory_order_relaxed);
}

void LinkSender::updateStatus()
{
    Engine &e = *owned_;
    const auto now = std::chrono::steady_clock::now();
    if (const uint64_t committed = committed_.load(); committed != e.committedSeen) {
        e.committedSeen = committed;
        e.sentAt = now;
    }
    const double session = e.peer->link.captureAppSessionState().tempo();
    const size_t peers = e.peer->link.numPeers();
    const double seconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    const bool differs = e.tempo.update(hostTempo_.load(), session, peers > 0, seconds);
    const bool waiting = now - e.sentAt > 1s;
    status_.store(waiting ? Status::Waiting : differs ? Status::TempoDiffers : Status::Sending,
                  std::memory_order_relaxed);
    // Blocks that found no room or no listener, unless nobody has listened for a while.
    const uint64_t skipped = idle_.load() + oversized_.load();
    skipped_.store(e.skips.update(seconds, waiting ? 0 : skipped - e.skippedSeen), std::memory_order_relaxed);
    e.skippedSeen = skipped;
    peers_.store(static_cast<int>(peers), std::memory_order_relaxed);
    sessionTempo_.store(session, std::memory_order_relaxed);
}

void LinkSender::open(double tempo)
{
    std::lock_guard<std::mutex> lock(gMutex);
    auto peer = gPeer.lock();
    if (!peer)
        gPeer = peer = std::make_shared<Peer>(tempo);
    const int index = name_.load(std::memory_order_relaxed);
    const Taken taken = takeName(index);
    const std::string name = text(taken);
    try {
        owned_ = std::make_unique<Engine>(std::move(peer), name, static_cast<size_t>(maxFrames_.load()) * 2);
    } catch (...) {
        giveBack(taken);
        throw;
    }
    owned_->taken = taken;
    owned_->settleUntil = std::chrono::steady_clock::now() + kSettle;
    number_.store(taken.number, std::memory_order_relaxed);
    blocks_ = committed_ = idle_ = oversized_ = resets_ = 0;
    engine_.store(owned_.get(), std::memory_order_seq_cst);
    fprintf(stderr, "NightjarSend: open, channel \"%s\"\n", name.c_str());
}

void LinkSender::close()
{
    if (!owned_)
        return;
    engine_.store(nullptr, std::memory_order_seq_cst);
    while (inProcess_.load(std::memory_order_seq_cst))
        std::this_thread::sleep_for(1ms);
    {
        std::lock_guard<std::mutex> lock(gMutex);   // the last one ends the peer: none may start meanwhile
        giveBack(owned_->taken);
        fprintf(stderr, "NightjarSend: closed \"%s\"\n", owned_->name.c_str());
        owned_.reset();
    }
    number_.store(0, std::memory_order_relaxed);
    peers_.store(0, std::memory_order_relaxed);
    skipped_.store(0, std::memory_order_relaxed);
    sessionTempo_.store(0.0, std::memory_order_relaxed);
}

void LinkSender::rename()
{
    const int index = name_.load(std::memory_order_relaxed);
    const auto now = std::chrono::steady_clock::now();
    const bool chosen = index != owned_->taken.index;
    if (!chosen && (owned_->taken.number == 0 || now >= owned_->settleUntil))
        return;
    std::lock_guard<std::mutex> lock(gMutex);
    if (chosen) {
        giveBack(owned_->taken);
        owned_->taken = takeName(index);
        owned_->settleUntil = now + kSettle;
    } else {
        const Taken better = settled(owned_->taken);
        if (isTaken(better))   // its own, or one that isn't free yet
            return;
        giveBack(owned_->taken);
        gTaken.push_back(better);
        owned_->taken = better;
    }
    owned_->name = text(owned_->taken);
    owned_->sink.setName(owned_->name);
    number_.store(owned_->taken.number, std::memory_order_relaxed);
    fprintf(stderr, "NightjarSend: renamed to \"%s\"\n", owned_->name.c_str());
}

void LinkSender::askMixer()
{
    const float left = peakLeft_.exchange(0.0f, std::memory_order_relaxed), right = peakRight_.exchange(0.0f, std::memory_order_relaxed);
    if (board_)
        muted_.store(board_->tell(owned_->name, left, right), std::memory_order_relaxed);
}

void LinkSender::report()
{
    const auto state = owned_->peer->link.captureAppSessionState();
    fprintf(stderr,
            "NightjarSend: \"%s\" peers=%zu linkTempo=%.3f hostTempo=%.3f ctx=0x%x rate=%.0f frames=%d latency=%u "
            "blocks=%llu committed=%llu idle=%llu oversized=%llu resets=%llu worst_us=%.1f\n",
            owned_->name.c_str(), owned_->peer->link.numPeers(), state.tempo(), hostTempo_.load(), contextFlags_.load(), rate_.load(),
            lastFrames_.load(), latency_.load(), static_cast<unsigned long long>(blocks_.load()),
            static_cast<unsigned long long>(committed_.load()), static_cast<unsigned long long>(idle_.load()),
            static_cast<unsigned long long>(oversized_.load()), static_cast<unsigned long long>(resets_.load()),
            worstNanos_.exchange(0) / 1000.0);
}

void LinkSender::run()
{
    normalPriority();
    pthread_setname_np(pthread_self(), "nightjar-send");
    int tempoWait = 0;
    auto nextReport = std::chrono::steady_clock::now(), nextColor = nextReport;

    std::unique_lock<std::mutex> lock(mutex_);
    while (!quit_) {
        lock.unlock();
        try {
            const bool want = enabled_.load(std::memory_order_relaxed);
            if (!want) {
                close();
                status_.store(Status::Off, std::memory_order_relaxed);
                tempoWait = 0;
            } else if (!owned_) {
                const double tempo = hostTempo_.load(std::memory_order_relaxed);
                if (tempo <= 0.0 && ++tempoWait < 20) {
                    // Wait up to a second for the host's tempo: a new session starts with it.
                } else {
                    open(tempo > 0.0 ? tempo : 120.0);
                    askMixer();
                    nextReport = std::chrono::steady_clock::now() + 1s;
                }
            } else {
                rename();
                updateStatus();
                askMixer();
                if (std::chrono::steady_clock::now() >= nextReport) {
                    report();
                    nextReport += 1s;
                }
                if (colors_ && std::chrono::steady_clock::now() >= nextColor) {
                    colors_->tell(owned_->name);
                    nextColor = std::chrono::steady_clock::now() + ColorTeller::kEvery;
                }
            }
        } catch (const std::exception &error) {
            fprintf(stderr, "NightjarSend: %s\n", error.what());
            enabled_.store(false);
        }
        lock.lock();
        wake_.wait_for(lock, 50ms, [this] { return quit_; });
    }
    lock.unlock();
    close();
    status_.store(Status::Off, std::memory_order_relaxed);
}

} // namespace linksend
