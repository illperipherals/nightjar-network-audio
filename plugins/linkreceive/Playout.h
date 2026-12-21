// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace linkreceive {

/// One received piece of audio. `micros` is the local host time at which its first frame belongs
/// on the session's timeline, so the playout knows nothing about beats or tempo.
struct Packet
{
    static constexpr int kMaxFrames = 640;
    uint32_t stream = 0;     // changes with every subscription
    uint64_t count = 0;      // consecutive in a stream without loss
    double micros = 0.0;
    double arrived = 0.0;    // local host time at which it came
    uint32_t rate = 0;
    int frames = 0;
    std::array<int16_t, kMaxFrames * 2> samples;   // always stereo
};

/// Plays packets a fixed time after the moment they belong to. One thread pushes, the audio thread
/// renders; both are free of locks and allocations. Clock drift and sample rates are handled by
/// resampling, missing audio by short fades to and from silence. Stale audio is never repeated.
class Playout
{
public:
    static constexpr double kLeadMs = 2.0;      // audio must be there this long before it is played
    static constexpr int64_t kRing = 1 << 19;   // frames: 10.9 s at 48 kHz, 5.4 s at 96 kHz

    struct Stats   // written by the audio thread
    {
        std::atomic<uint64_t> packets{0}, lost{0}, dropouts{0}, seeks{0};
        std::atomic<uint64_t> late{0};           // came but were not used: twice, too late, or from an older stream
        std::atomic<uint64_t> reordered{0};      // had been taken for lost, then came after all. They count in `lost` too
        std::atomic<uint64_t> recovered{0};      // of those: in time, so they were played
        std::atomic<uint64_t> missed{0};         // lost and never came in time: counted when their time to be played has come
        std::atomic<uint64_t> leftOutMicros{0};  // time that the sender skipped although no packet is missing
        std::atomic<float> fillMs{0}, minFillMs{1e9f}, errorMs{0};
        std::atomic<uint32_t> rate{0};
    };

    Playout() : ring_((kRing + kTaps) * 2, 0.0f), tag_(kRing, -1), queue_(kQueue)
    {
        for (size_t i = 0; i < tables_.size(); ++i)
            design(tables_[i], kCutoff[i]);
    }

    // ---- producer thread
    Packet *beginPush()
    {
        const uint32_t w = write_.load(std::memory_order_relaxed);
        if (w - read_.load(std::memory_order_acquire) >= kQueue) {
            overflow_.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        return &queue_[w % kQueue];
    }
    void endPush() { write_.store(write_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
    uint64_t overflow() const { return overflow_.load(std::memory_order_relaxed); }

    // ---- audio thread
    /// `micros`: host time at which the first frame of this block is heard. Returns false if the
    /// whole block is silent.
    bool render(float *left, float *right, int frames, double outRate, double micros, double delayMicros, bool play)
    {
        drain();
        expire();
        memset(left, 0, sizeof(float) * static_cast<size_t>(frames));
        memset(right, 0, sizeof(float) * static_cast<size_t>(frames));
        if (!haveStream_)
            return false;

        delayMicros = std::min(delayMicros, 1e6 * static_cast<double>(kRing) / rate_ - 500000.0);
        const double ideal = (micros - delayMicros - offset_) * rate_ / 1e6;
        double error = ideal - pos_;   // in source frames
        if (env_ <= 0.0f) {
            seek(ideal);
            error = 0.0;
        } else if (std::fabs(error) > kSeekSeconds * rate_) {
            seeking_ = true;
        }
        const double nominal = rate_ / outRate;
        const double trim = std::clamp(error / rate_ / kPullSeconds, -kMaxTrim, kMaxTrim);
        const double step = nominal * (1.0 + trim);
        const auto &table = tables_[nominal <= 1.02 ? 0 : nominal <= 1.1 ? 1 : 2];
        const float fade = static_cast<float>(step / (kFade - 2));
        bool sounded = false;

        for (int i = 0; i < frames; ++i) {
            const bool open = play && !seeking_ && !switching_ && run_ >= kWindow;
            if (!open && env_ > 0.0f && !falling_) {
                falling_ = true;
                if (play && !seeking_ && !switching_)
                    stats.dropouts.fetch_add(1, std::memory_order_relaxed);
            }
            if (open)
                falling_ = false;
            env_ = open ? std::min(1.0f, env_ + fade) : std::max(0.0f, env_ - fade);
            if (env_ > 0.0f) {
                interpolate(table, left[i], right[i]);
                left[i] *= env_;
                right[i] *= env_;
                sounded = true;
            } else if (seeking_) {
                seek((micros + i * 1e6 / outRate - delayMicros - offset_) * rate_ / 1e6);
                stats.seeks.fetch_add(1, std::memory_order_relaxed);
                continue;
            }
            advance(step);
        }
        const float fill = static_cast<float>(1e3 * (static_cast<double>(end_) - pos_) / rate_);
        stats.fillMs.store(fill, std::memory_order_relaxed);
        if (env_ > 0.0f && fill < stats.minFillMs.load(std::memory_order_relaxed))
            stats.minFillMs.store(fill, std::memory_order_relaxed);
        stats.errorMs.store(static_cast<float>(1e3 * error / rate_), std::memory_order_relaxed);
        return sounded;
    }

    Stats stats;

private:
    static constexpr uint32_t kQueue = 2048;
    static constexpr int kMaxDrain = 32;        // packets per block: bounds the work after a network stall
    static constexpr uint64_t kSlots = 64;      // places kept for missing packets, as far back as `seen_` reaches
    struct Slot { uint64_t count = 0; int64_t start = 0; int frames = 0; bool open = false; };
    static constexpr int kTaps = 32, kPhases = 512;
    static constexpr int kFade = 48;            // source frames, 1 ms at 48 kHz
    static constexpr int kAhead = kTaps / 2 + kFade;
    static constexpr int kWindow = kAhead + kTaps / 2;   // frames that must exist around the position
    static constexpr double kSeekSeconds = 0.010;        // further off than this: fade, jump, fade
    static constexpr double kPullSeconds = 1.0, kMaxTrim = 0.003;   // closer: bend the speed, 5 cents at most
    static constexpr double kBreakMicros = 20000.0;
    static constexpr double kHoleMicros = 10000.0;       // a smaller step may be jitter of the time stamps
    static constexpr std::array<double, 3> kCutoff = {1.0, 0.91, 0.48};
    using Table = std::array<float, (kPhases + 1) * kTaps>;

    static double bessel(double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k) {
            term *= (x / 2 / k) * (x / 2 / k);
            sum += term;
        }
        return sum;
    }

    static void design(Table &table, double cutoff)
    {
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0.0;
            std::array<double, kTaps> h;
            for (int k = 0; k < kTaps; ++k) {
                const double x = k - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
                const double w = x / (kTaps / 2);
                const double a = M_PI * x * cutoff;
                h[k] = (std::fabs(a) < 1e-12 ? 1.0 : std::sin(a) / a)
                       * (std::fabs(w) >= 1.0 ? 0.0 : bessel(7.0 * std::sqrt(1.0 - w * w)));
                sum += h[k];
            }
            for (int k = 0; k < kTaps; ++k)
                table[static_cast<size_t>(p * kTaps + k)] = static_cast<float>(h[k] / sum);
        }
    }

    static int64_t wrap(int64_t frame) { return frame & (kRing - 1); }
    bool valid(int64_t frame) const { return tag_[static_cast<size_t>(wrap(frame))] == frame; }

    void drain()
    {
        for (int n = 0; n < kMaxDrain; ++n) {
            const uint32_t r = read_.load(std::memory_order_relaxed);
            if (r == write_.load(std::memory_order_acquire))
                return;
            const Packet &p = queue_[r % kQueue];
            if (haveStream_ && static_cast<int32_t>(p.stream - stream_) < 0) {   // streams are numbered upwards
                stats.late.fetch_add(1, std::memory_order_relaxed);
                read_.store(r + 1, std::memory_order_release);
                continue;
            }
            if (haveStream_ && p.stream != stream_ && env_ > 0.0f) {
                switching_ = true;   // fade the old stream out first
                return;
            }
            place(p);
            read_.store(r + 1, std::memory_order_release);
        }
    }

    void place(const Packet &p)
    {
        if (!haveStream_ || p.stream != stream_ || static_cast<double>(p.rate) != rate_) {
            // Frames keep counting up, so nothing of the old stream can pass for the new one.
            const int64_t start = end_ + kRing;
            haveStream_ = true;
            stream_ = p.stream;
            rate_ = p.rate;
            stats.rate.store(p.rate, std::memory_order_relaxed);
            end_ = start;
            offset_ = p.micros - 1e6 * static_cast<double>(start) / rate_;
            settled_ = 0.0;
            seen_ = ~uint64_t{0};   // what came before the stream is not missed
            lag_ = p.arrived - p.micros;
            for (Slot &slot : slots_)
                close(slot);
            env_ = 0.0f;
            seeking_ = switching_ = falling_ = false;
        } else {
            if (p.count <= count_) {
                if (const uint64_t back = count_ - p.count; back < 64 && (seen_ >> back & 1) == 0) {
                    seen_ |= uint64_t{1} << back;
                    stats.reordered.fetch_add(1, std::memory_order_relaxed);
                    if (fill(p)) {
                        stats.recovered.fetch_add(1, std::memory_order_relaxed);
                        stats.packets.fetch_add(1, std::memory_order_relaxed);
                        return;
                    }
                }
                stats.late.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            const uint64_t missing = p.count - count_ - 1;
            seen_ = missing < 63 ? seen_ << (missing + 1) | 1 : 1;
            // After a hole the packets lag behind their time stamps as before. If the session's time moved
            // forward instead, they come sooner after them than any since it last moved back.
            const double lag = p.arrived - p.micros;
            const double skipped = p.micros - next_ - static_cast<double>(missing) * 1e6 * frames_ / rate_;
            if (missing == 0 && skipped > kHoleMicros && lag > lag_ - skipped / 2)
                stats.leftOutMicros.fetch_add(static_cast<uint64_t>(skipped), std::memory_order_relaxed);
            lag_ = skipped < -kHoleMicros ? lag : std::min(lag_, lag);
            const int64_t expected = std::llround((p.micros - offset_) * rate_ / 1e6);
            const double ahead = static_cast<double>(expected - end_) / rate_ * 1e6;
            if (missing > 0) {
                stats.lost.fetch_add(missing, std::memory_order_relaxed);
                const int64_t guess = end_ + static_cast<int64_t>(missing) * frames_;
                if (std::llabs(guess - expected) <= kFade) {
                    // The hole is exactly as long as the missing packets: keep their places, in case they still come
                    const uint64_t kept = std::min(missing, kSlots);
                    stats.missed.fetch_add(missing - kept, std::memory_order_relaxed);
                    for (uint64_t k = missing - kept; k < missing; ++k) {
                        Slot &slot = slots_[(count_ + 1 + k) % kSlots];
                        close(slot);
                        slot = {count_ + 1 + k, end_ + static_cast<int64_t>(k) * frames_, frames_, true};
                    }
                    end_ = guess;
                } else {
                    stats.missed.fetch_add(missing, std::memory_order_relaxed);
                    end_ = std::max(end_, expected);
                }
            } else if (ahead > kBreakMicros) {
                end_ = expected;   // the sender paused: leave the hole where it was
            }
            const double behind = p.micros - 1e6 * static_cast<double>(end_) / rate_ - offset_;
            if (std::fabs(behind) > kBreakMicros) {
                offset_ += behind;   // the timeline moved
                settled_ = 0.0;
            } else {
                // The timestamps carry jitter, the frame count does not: average over a second.
                const double length = p.frames / rate_;
                settled_ = std::min(settled_ + length, 1.0);
                offset_ += behind * length / settled_;
            }
        }
        count_ = p.count;
        frames_ = p.frames;
        next_ = p.micros + 1e6 * p.frames / rate_;
        write(p, end_);
        end_ += p.frames;
        stats.packets.fetch_add(1, std::memory_order_relaxed);
    }

    /// A packet that came after newer ones goes into the place kept for it, if none of it has been needed yet.
    bool fill(const Packet &p)
    {
        Slot &slot = slots_[p.count % kSlots];
        if (!slot.open || slot.count != p.count || slot.frames != p.frames)
            return false;   // its place is not known: the hole was not as long as the missing packets
        // The position has looked kAhead frames ahead for frames that exist; behind that, a hole is already a dropout
        if (slot.start <= static_cast<int64_t>(pos_) + kAhead)
            return false;
        for (int i = 0; i < p.frames; ++i)
            if (valid(slot.start + i))
                return false;
        write(p, slot.start);
        slot.open = false;
        return true;
    }

    /// Places that the position has reached can no longer be filled.
    void expire()
    {
        for (Slot &slot : slots_)
            if (slot.open && slot.start <= static_cast<int64_t>(pos_) + kAhead)
                close(slot);
    }

    void close(Slot &slot)
    {
        if (slot.open)
            stats.missed.fetch_add(1, std::memory_order_relaxed);
        slot.open = false;
    }

    void write(const Packet &p, int64_t start)
    {
        for (int i = 0; i < p.frames; ++i) {
            const auto at = static_cast<size_t>(wrap(start + i));
            const float l = static_cast<float>(p.samples[static_cast<size_t>(2 * i)]) / 32768.0f;
            const float r = static_cast<float>(p.samples[static_cast<size_t>(2 * i + 1)]) / 32768.0f;
            ring_[2 * at] = l;
            ring_[2 * at + 1] = r;
            if (at < kTaps) {   // mirrored, so that the filter reads without wrapping
                ring_[2 * (at + kRing)] = l;
                ring_[2 * (at + kRing) + 1] = r;
            }
            tag_[at] = start + i;
        }
    }

    void seek(double to)
    {
        pos_ = std::max(to, 0.0);
        seeking_ = falling_ = false;
        const auto base = static_cast<int64_t>(pos_);
        run_ = 0;
        for (int64_t f = base + kAhead; run_ < kWindow && f >= 0 && valid(f); --f)
            ++run_;
    }

    void advance(double step)
    {
        const auto before = static_cast<int64_t>(pos_);
        pos_ += step;
        for (int64_t f = before + 1; f <= static_cast<int64_t>(pos_); ++f)
            run_ = valid(f + kAhead) ? std::min(run_ + 1, kWindow) : 0;
    }

    void interpolate(const Table &table, float &left, float &right) const
    {
        const auto base = static_cast<int64_t>(pos_);
        const float phase = static_cast<float>(pos_ - static_cast<double>(base)) * kPhases;
        const int p = std::min(static_cast<int>(phase), kPhases - 1);
        const float t = phase - static_cast<float>(p);
        const float *a = &table[static_cast<size_t>(p * kTaps)];
        const float *b = a + kTaps;
        const float *s = &ring_[static_cast<size_t>(2 * wrap(base - (kTaps / 2 - 1)))];
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < kTaps; ++k) {
            const float h = a[k] + t * (b[k] - a[k]);
            l += h * s[2 * k];
            r += h * s[2 * k + 1];
        }
        left = l;
        right = r;
    }

    std::vector<float> ring_;
    std::vector<int64_t> tag_;   // which frame a slot of the ring holds
    std::vector<Packet> queue_;
    std::array<Table, 3> tables_;
    std::array<Slot, kSlots> slots_{};   // audio thread only
    alignas(64) std::atomic<uint32_t> write_{0};
    std::atomic<uint64_t> overflow_{0};
    alignas(64) std::atomic<uint32_t> read_{0};

    // Audio thread only
    bool haveStream_ = false, seeking_ = false, switching_ = false, falling_ = false;
    uint32_t stream_ = 0;
    double rate_ = 48000.0;
    uint64_t count_ = 0;
    uint64_t seen_ = 0;      // bit n: packet count_ - n came
    double next_ = 0.0;      // the time stamp that the next packet should have
    double lag_ = 0.0;       // the least a packet came after its time stamp since the session's time moved
    int frames_ = 0;
    int64_t end_ = 0;        // the frame after the newest one
    double offset_ = 0.0;    // host time of frame 0
    double settled_ = 0.0;   // seconds the offset has been averaged over
    double pos_ = 0.0;
    int run_ = 0;            // consecutive frames that exist, up to kAhead past the position
    float env_ = 0.0f;
};

} // namespace linkreceive
