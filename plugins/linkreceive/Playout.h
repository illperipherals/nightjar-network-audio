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
#ifdef __SSE2__
#include <emmintrin.h>
#endif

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
        std::atomic<uint64_t> recovered{0};      // of those: in time, so they were played in order
        std::atomic<uint64_t> missed{0};         // lost and never came in time: counted when the audio after them had to be placed
        std::atomic<uint64_t> leftOutMicros{0};  // time that the sender skipped although no packet is missing
        std::atomic<float> fillMs{0}, minFillMs{1e9f}, errorMs{0};
        std::atomic<uint32_t> rate{0};
    };

    Playout() : ring_((kRing + kTaps) * 2, 0.0f), tag_(kRing, ~uint32_t{0}), queue_(kQueue), held_(kHold), heldCount_(kHold, 0)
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
        memset(left, 0, sizeof(float) * static_cast<size_t>(frames));
        memset(right, 0, sizeof(float) * static_cast<size_t>(frames));
        if (!haveStream_)
            return false;

        delayMicros = std::min(delayMicros, 1e6 * static_cast<double>(kRing) / rate_ - 500000.0);
        if (held_n_ > 0) {
            // Packets wait behind a gap until this block would reach it; then the gap is given up
            const double head = env_ > 0.0f ? pos_ : (micros - delayMicros - offset_) * rate_ / 1e6;
            const double need = kAhead + kTaps + 1.01 * frames * rate_ / outRate;
            while (held_n_ > 0 && static_cast<double>(end_) - head <= need)
                releaseOne();
        }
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
        // Audio in hand includes what waits behind a gap, taking each missing packet to be as long as the last one
        const double held = held_n_ > 0 ? static_cast<double>(highest_ - count_) * frames_ : 0.0;
        const float fill = static_cast<float>(1e3 * (static_cast<double>(end_) + held - pos_) / rate_);
        stats.fillMs.store(fill, std::memory_order_relaxed);
        if (env_ > 0.0f && fill < stats.minFillMs.load(std::memory_order_relaxed))
            stats.minFillMs.store(fill, std::memory_order_relaxed);
        stats.errorMs.store(static_cast<float>(1e3 * error / rate_), std::memory_order_relaxed);
        return sounded;
    }

    Stats stats;

private:
    static constexpr uint32_t kQueue = 512;     // packets: 1.3 s of 120 frames at 48 kHz
    static constexpr int kMaxDrain = 32;        // packets per block: bounds the work after a network stall
    static constexpr uint64_t kHold = 256;      // packets that can wait behind a gap: 0.7 s of 128 frames at 48 kHz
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
    /// The tags hold the low half of a frame's number, which comes round again after 2^32 frames (a day at 48 kHz).
    /// So only the last ring's length of frames can be valid: what is older must not pass for new audio.
    bool valid(int64_t frame) const
    {
        return frame < end_ && frame >= end_ - kRing
               && tag_[static_cast<size_t>(wrap(frame))] == static_cast<uint32_t>(frame);
    }

    void drain()
    {
        for (int n = 0; n < kMaxDrain; ++n) {
            const uint32_t r = read_.load(std::memory_order_relaxed);
            if (r == write_.load(std::memory_order_acquire))
                return;
            const Packet &p = queue_[r % kQueue];
            if (haveStream_ && static_cast<int32_t>(p.stream - stream_) < 0) {   // streams are numbered upwards
                stats.late.fetch_add(1, std::memory_order_relaxed);
            } else if (!haveStream_ || p.stream != stream_ || static_cast<double>(p.rate) != rate_) {
                releaseAll();   // what waited for the old stream still plays
                if (haveStream_ && p.stream != stream_ && env_ > 0.0f) {
                    switching_ = true;   // fade the old stream out first
                    return;
                }
                place(p);
                highest_ = p.count;
                seen_ = ~uint64_t{0};   // what came before the stream is not missed
            } else {
                accept(p);
            }
            read_.store(r + 1, std::memory_order_release);
        }
    }

    /// A packet of the current stream. Packets are placed strictly in the order of their counts, so their sizes don't
    /// matter: one that comes after a gap waits until the gap is filled or its time to be played comes.
    void accept(const Packet &p)
    {
        const uint64_t k = p.count;
        if (k > highest_) {
            const uint64_t missing = k - highest_ - 1;
            stats.lost.fetch_add(missing, std::memory_order_relaxed);
            seen_ = missing < 63 ? seen_ << (missing + 1) | 1 : 1;
            highest_ = k;
        } else if (const uint64_t back = highest_ - k; back < 64 && (seen_ >> back & 1) == 0) {
            seen_ |= uint64_t{1} << back;
            stats.reordered.fetch_add(1, std::memory_order_relaxed);
            if (k <= count_) {   // its gap was given up already
                stats.late.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            stats.recovered.fetch_add(1, std::memory_order_relaxed);
        } else {   // sent twice, or too far back to tell
            stats.late.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (k == count_ + 1) {
            place(p);
            flush();
            return;
        }
        while (held_n_ > 0 && k - count_ - 1 >= kHold)
            releaseOne();
        if (k - count_ - 1 >= kHold) {   // nothing waits, and this is too far ahead to wait: give the gap up
            place(p);
            return;
        }
        held_[k % kHold] = p;
        heldCount_[k % kHold] = k;
        ++held_n_;
    }

    /// Places the packets that follow on without a gap.
    void flush()
    {
        while (held_n_ > 0 && heldCount_[(count_ + 1) % kHold] == count_ + 1) {
            const size_t i = (count_ + 1) % kHold;
            heldCount_[i] = 0;
            --held_n_;
            place(held_[i]);
        }
    }

    /// Gives up the first gap: places the next packet that waits, and those that follow on.
    void releaseOne()
    {
        for (uint64_t c = count_ + 2; c <= highest_ && c <= count_ + kHold; ++c) {
            const size_t i = c % kHold;
            if (heldCount_[i] == c) {
                heldCount_[i] = 0;
                --held_n_;
                place(held_[i]);
                flush();
                return;
            }
        }
        // Not reached: every waiting packet lies within kHold after count_. Never leave one behind that could play later
        std::fill(heldCount_.begin(), heldCount_.end(), uint64_t{0});
        held_n_ = 0;
    }

    void releaseAll()
    {
        while (held_n_ > 0)
            releaseOne();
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
            lag_ = p.arrived - p.micros;
            env_ = 0.0f;
            seeking_ = switching_ = falling_ = false;
        } else {
            if (p.count <= count_) {   // accept() lets none through
                stats.late.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            const uint64_t missing = p.count - count_ - 1;
            // After a hole the packets lag behind their time stamps as before. If the session's time moved
            // forward instead, they come sooner after them than any since it last moved back.
            const double lag = p.arrived - p.micros;
            const double skipped = p.micros - next_ - static_cast<double>(missing) * 1e6 * frames_ / rate_;
            if (missing == 0 && skipped > kHoleMicros && lag > lag_ - skipped / 2)
                stats.leftOutMicros.fetch_add(static_cast<uint64_t>(skipped), std::memory_order_relaxed);
            lag_ = skipped < -kHoleMicros ? lag : std::min(lag_, lag);
            // Never further than the ring is long, or old tags could match (see valid()): the offset takes the rest
            const int64_t expected = std::min(std::llround((p.micros - offset_) * rate_ / 1e6), static_cast<long long>(end_ + kRing));
            const double ahead = static_cast<double>(expected - end_) / rate_ * 1e6;
            if (missing > 0) {
                stats.missed.fetch_add(missing, std::memory_order_relaxed);
                const int64_t guess = end_ + static_cast<int64_t>(missing) * frames_;
                end_ = std::llabs(guess - expected) <= kFade ? guess : std::max(end_, expected);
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
            tag_[at] = static_cast<uint32_t>(start + i);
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
#ifdef __SSE2__   // four taps at a time: the compiler may not reorder float sums by itself
        const __m128 between = _mm_set1_ps(t);
        __m128 low = _mm_setzero_ps(), high = _mm_setzero_ps();   // left, right, left, right
        for (int k = 0; k < kTaps; k += 4) {
            const __m128 from = _mm_loadu_ps(a + k);
            const __m128 h = _mm_add_ps(from, _mm_mul_ps(between, _mm_sub_ps(_mm_loadu_ps(b + k), from)));
            low = _mm_add_ps(low, _mm_mul_ps(_mm_unpacklo_ps(h, h), _mm_loadu_ps(s + 2 * k)));
            high = _mm_add_ps(high, _mm_mul_ps(_mm_unpackhi_ps(h, h), _mm_loadu_ps(s + 2 * k + 4)));
        }
        __m128 sum = _mm_add_ps(low, high);
        sum = _mm_add_ps(sum, _mm_movehl_ps(sum, sum));
        left = _mm_cvtss_f32(sum);
        right = _mm_cvtss_f32(_mm_shuffle_ps(sum, sum, 1));
#else
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < kTaps; ++k) {
            const float h = a[k] + t * (b[k] - a[k]);
            l += h * s[2 * k];
            r += h * s[2 * k + 1];
        }
        left = l;
        right = r;
#endif
    }

    std::vector<float> ring_;
    std::vector<uint32_t> tag_;   // which frame a slot of the ring holds, see valid()
    std::vector<Packet> queue_;
    std::array<Table, 3> tables_;
    std::vector<Packet> held_;            // audio thread only: packets waiting behind a gap, at count % kHold
    std::vector<uint64_t> heldCount_;     // the count each place holds; 0 for none, counts start at 1
    alignas(64) std::atomic<uint32_t> write_{0};
    std::atomic<uint64_t> overflow_{0};
    alignas(64) std::atomic<uint32_t> read_{0};

    // Audio thread only
    bool haveStream_ = false, seeking_ = false, switching_ = false, falling_ = false;
    uint32_t stream_ = 0;
    double rate_ = 48000.0;
    uint64_t count_ = 0;
    uint64_t seen_ = 0;      // bit n: packet highest_ - n came
    uint64_t highest_ = 0;   // the highest count that came in this stream
    uint64_t held_n_ = 0;    // packets waiting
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
