// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "Sinc.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace linkreceive {

/// Remembers the last seconds of what Receive played. A take makes a loop of the last bars, which goes on from
/// there on the session's bars; slices of it play from the pads. Everything runs on the audio thread, without
/// allocations: only the constructor allocates. One other thread may fetch the loop, with lent() and giveBack().
///
/// A loop holds the bars up to the moment of the take, so it starts wherever that was, not on a bar line. Where it
/// plays follows from the beat alone, so it needs no waiting for the next bar.
class Catch
{
public:
    static constexpr int kSlices = 16;
    static constexpr int kBeatsPerBar = 4;
    static constexpr int64_t kRing = 1 << 20;   // frames: 21.8 s at 48 kHz

    struct Clock
    {
        bool locked = false;       // false: no session to go by, the beat runs on by itself
        double beat = 0.0;         // of the session, when the first frame of this block is heard
        double delayBeats = 0.0;   // how far the received audio is behind that
        double tempo = 0.0;        // BPM
    };

    enum class Kind { Take, Release, Toggle, Slice, Lift, Keep };
    struct Event
    {
        int at = 0;       // frame in the block. Events come in order
        Kind kind = Kind::Take;
        int slice = 0;    // for Slice
        int note = 0;     // for Slice and Lift: which key
    };

    Catch() : ring_(static_cast<size_t>(kRing) * 2, 0), store_(static_cast<size_t>(kRing) * 2, 0)
    {
        Sinc::design(table_, 1.0);
        voices_[0] = {Source::Live, 0, 0.0, 1.0f, 0.0f, true};
    }

    /// Takes what was received, remembers it, and leaves in its place what is to be heard. `heard`: it isn't all
    /// silence. `bars`: how many a take asks for; it gets half, a quarter ... if there aren't as many yet.
    /// Returns false if the whole block is silent.
    bool process(float *left, float *right, int frames, double rate, const Clock &clock, int bars, bool heard,
                 const Event *events, int count)
    {
        if (clock.tempo > 0.0)
            tempo_ = clock.tempo;
        perFrame_ = tempo_ / 60.0 / rate;
        beat_ = clock.locked ? clock.beat : next_;
        next_ = beat_ + frames * perFrame_;
        if (clock.locked)
            delay_ = clock.delayBeats;
        rate_ = rate;
        record(left, right, frames, heard);
        follow();

        bool sounded = false;
        int e = 0;
        for (int i = 0; i < frames; ++i) {
            for (; e < count && events[e].at <= i; ++e)
                act(events[e], i, frames, bars);
            float l = 0.0f, r = 0.0f;
            for (Voice &v : voices_) {
                if (v.source == Source::None)
                    continue;
                v.gain = v.rising ? std::min(1.0f, v.gain + v.step) : v.gain - 1.0f / kFade;
                if (v.gain <= 0.0f && !v.rising) {
                    v.source = Source::None;
                    continue;
                }
                float a = left[i], b = right[i];
                if (v.source == Source::Loop) {
                    read(loops_[v.loop], v.pos, a, b);
                    v.pos += speed_;
                    if (v.pos >= static_cast<double>(loops_[v.loop].length))
                        v.pos -= static_cast<double>(loops_[v.loop].length);
                    sounded = true;
                }
                l += v.gain * a;
                r += v.gain * b;
            }
            left[i] = l;
            right[i] = r;
        }
        for (; e < count; ++e)   // none should be left
            act(events[e], frames - 1, frames, bars);
        copy(frames);
        lend();
        return sounded || heard;
    }

    /// Back to the received audio, and forget everything.
    void reset()
    {
        if (caught_)
            release();
        filled_ = 0;
    }

    /// The loop for another thread, once Keep asked for it and it is copied out of the ring. Its frames stay as they
    /// are until giveBack(): a new loop then plays from the ring, which has room for a third of a second of waiting.
    struct Lent
    {
        const int16_t *samples = nullptr;   // stereo
        int64_t length = 0, first = 0;      // frames. `first`: where a bar begins, as slice 1 does
        int bars = 0, number = 0;           // `number`: what keeping() gives while this loop is there
        double tempo = 0.0, rate = 0.0;
    };
    const Lent *lent() const { return lending_.load(std::memory_order_acquire) ? &lent_ : nullptr; }
    void giveBack() { lending_.store(false, std::memory_order_release); }
    /// The number of the wish to keep the loop that is there now, or 0. A new Keep has a new number.
    int keeping() const { return keeping_; }

    bool caught() const { return caught_; }
    int bars() const { return caught_ ? loops_[current_].bars : 0; }
    int slice() const { return held_; }   // the one that plays, or -1
    double seconds() const { return static_cast<double>(std::min(filled_, kRing - kMargin)) / rate_; }
    bool ready() const { return perFrame_ > 0.0 && filled_ >= kBeatsPerBar / perFrame_ + kSpare; }

private:
    static constexpr int kTaps = Sinc::kTaps;
    static constexpr int kFade = 240;           // frames, 5 ms at 48 kHz: between sources, and over the seam
    static constexpr int kAttack = 48;          // a slice starts this much early and fades in as fast: its hit stays whole
    static constexpr int64_t kSpare = kFade + 1;
    static constexpr int64_t kMargin = 1 << 14;   // the ring goes on being written while a loop is copied out of it
    static constexpr int kCopy = 64;            // frames copied for each one played
    static constexpr double kSeekSeconds = 0.010, kPullSeconds = 1.0, kMaxTrim = 0.003;   // as in Playout

    enum class Source { None, Live, Loop };
    struct Voice
    {
        Source source = Source::None;
        int loop = 0;
        double pos = 0.0;
        float gain = 0.0f, step = 0.0f;
        bool rising = false;
    };
    struct Loop
    {
        int64_t from = 0, length = 0, copied = 0;   // `from`: its first frame in the ring. `copied`: of it, in the store
        int bars = 0;
        double start = 0.0;   // the beat of its first frame, as if there were no delay
        double tempo = 0.0;
        std::array<int16_t, 2 * kFade> seam;   // its last frames, faded into those before its first
    };

    static size_t wrap(int64_t frame) { return static_cast<size_t>(frame & (kRing - 1)); }
    static double turn(double pos, double length)
    {
        pos -= std::floor(pos / length) * length;
        return pos < length ? pos : 0.0;
    }

    void record(const float *left, const float *right, int frames, bool heard)
    {
        if (heard || filled_ > 0)   // from the first sound on
            filled_ = std::min(filled_ + frames, kRing);
        const auto toInt = [](float x) { return static_cast<int16_t>(std::lrint(std::clamp(x, -1.0f, 1.0f) * 32767.0f)); };
        for (int i = 0; i < frames; ++i) {
            const size_t at = 2 * wrap(end_ + i);
            ring_[at] = toInt(left[i]);
            ring_[at + 1] = toInt(right[i]);
        }
        end_ += frames;
    }

    void act(const Event &event, int at, int frames, int bars)
    {
        switch (event.kind) {
        case Kind::Take: take(at, frames, bars); break;
        case Kind::Release: release(); break;
        case Kind::Toggle:
            if (caught_)
                release();
            else
                take(at, frames, bars);
            break;
        case Kind::Keep:
            if (caught_) {
                keeping_ = ++wishes_;
                asked_ = true;
            }
            break;
        case Kind::Slice:
            if (!caught_) {
                take(at, frames, bars);   // the first pad catches
                break;
            }
            held_ = std::clamp(event.slice, 0, kSlices - 1);
            note_ = event.note;
            {
                // Slice 1 begins on the first bar line in the loop
                const Loop &loop = loops_[current_];
                const double beats = toLine(loop) + static_cast<double>(held_ * loop.bars * kBeatsPerBar) / kSlices;
                const auto length = static_cast<double>(loop.length);
                play(Source::Loop, turn(std::round(beats * framesPerBeat(loop)) - kAttack, length), 1.0f / kAttack);
            }
            break;
        case Kind::Lift:
            if (held_ >= 0 && event.note == note_) {
                held_ = -1;
                play(Source::Loop, target(beat_ + at * perFrame_), 1.0f / kFade);
            }
            break;
        }
    }

    void take(int at, int frames, int bars)
    {
        const int next = 1 - current_;
        if (perFrame_ <= 0.0 || used(next))
            return;
        const int64_t to = end_ - frames + at, there = std::min(filled_ - frames + at, kRing - kMargin);
        for (; bars >= 1; bars /= 2) {
            const auto length = static_cast<int64_t>(std::llround(bars * kBeatsPerBar / perFrame_));
            if (length + kSpare > there)
                continue;
            Loop &loop = loops_[next];
            loop.from = to - length;
            loop.length = length;
            loop.copied = 0;
            loop.bars = bars;
            loop.tempo = tempo_;
            forget();
            // It goes on from where it was, less the part of the delay that isn't whole bars: so it is on the bar
            const double odd = delay_ - std::round(delay_ / kBeatsPerBar) * kBeatsPerBar;
            loop.start = beat_ + at * perFrame_ - odd - bars * kBeatsPerBar;
            for (int i = 0; i < kFade; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / kFade;
                for (size_t c = 0; c < 2; ++c) {
                    const float out = ring_[2 * wrap(to - kFade + i) + c], in = ring_[2 * wrap(loop.from - kFade + i) + c];
                    loop.seam[2 * static_cast<size_t>(i) + c] = static_cast<int16_t>(std::lrint(out + t * (in - out)));
                }
            }
            current_ = next;
            caught_ = true;
            held_ = -1;
            speed_ = 1.0;
            play(Source::Loop, target(beat_ + at * perFrame_), 1.0f / kFade);
            return;
        }
    }

    void release()
    {
        caught_ = false;
        held_ = -1;
        forget();
        play(Source::Live, 0.0, 1.0f / kFade);
    }

    /// The loop that was to be kept is gone. What is lent already stays.
    void forget()
    {
        keeping_ = 0;
        asked_ = false;
    }

    /// Beats from the loop's first frame to the first bar line in it.
    static double toLine(const Loop &loop)
    {
        return std::ceil(loop.start / kBeatsPerBar - 1e-6) * kBeatsPerBar - loop.start;
    }

    double framesPerBeat(const Loop &loop) const
    {
        return static_cast<double>(loop.length) / (loop.bars * kBeatsPerBar);
    }

    /// Where the loop has to be at a beat of the session.
    double target(double beat) const
    {
        const Loop &loop = loops_[current_];
        return turn((beat - loop.start) * framesPerBeat(loop), static_cast<double>(loop.length));
    }

    /// Once a block: keeps the loop on the beat. A new tempo changes its speed, and its pitch with it.
    void follow()
    {
        if (!caught_)
            return;
        const Loop &loop = loops_[current_];
        speed_ = std::clamp(tempo_ / loop.tempo, 0.25, 4.0);
        if (held_ >= 0)
            return;   // a slice runs freely
        for (Voice &v : voices_)
            if (v.source == Source::Loop && v.rising) {
                const auto length = static_cast<double>(loop.length);
                const double to = target(beat_);
                double error = to - v.pos;
                error -= std::round(error / length) * length;
                if (std::fabs(error) > kSeekSeconds * rate_)
                    play(Source::Loop, to, 1.0f / kFade);
                else
                    speed_ *= 1.0 + std::clamp(error / rate_ / kPullSeconds, -kMaxTrim, kMaxTrim);
                return;
            }
    }

    bool used(int loop) const
    {
        return std::any_of(voices_.begin(), voices_.end(),
                           [&](const Voice &v) { return v.source == Source::Loop && v.loop == loop; });
    }

    /// Fades the others out and this one in.
    void play(Source source, double pos, float step)
    {
        Voice *free = &voices_[0];
        for (Voice &v : voices_) {
            v.rising = false;
            if (v.source == Source::None)
                v.gain = 0.0f;
            if (v.gain < free->gain)
                free = &v;
        }
        *free = {source, current_, pos, 0.0f, step, true};
    }

    /// Copies the loop out of the ring, once nothing plays the one before it any more.
    void copy(int frames)
    {
        Loop &loop = loops_[current_];
        if (!caught_ || loop.copied >= loop.length || used(1 - current_)
            || lending_.load(std::memory_order_acquire))
            return;
        const int64_t body = loop.length - kFade;
        for (int64_t left = static_cast<int64_t>(frames) * kCopy; left > 0 && loop.copied < body;) {
            const int64_t at = loop.from + loop.copied;
            const int64_t n = std::min({left, body - loop.copied, kRing - static_cast<int64_t>(wrap(at))});
            std::memcpy(&store_[static_cast<size_t>(2 * loop.copied)], &ring_[2 * wrap(at)], static_cast<size_t>(n) * 4);
            loop.copied += n;
            left -= n;
        }
        if (loop.copied == body) {
            std::memcpy(&store_[static_cast<size_t>(2 * body)], loop.seam.data(), sizeof loop.seam);
            loop.copied = loop.length;
        }
    }

    void lend()
    {
        const Loop &loop = loops_[current_];
        if (!asked_ || loop.copied < loop.length || lending_.load(std::memory_order_acquire))
            return;
        asked_ = false;
        lent_ = {store_.data(), loop.length, std::llround(toLine(loop) * framesPerBeat(loop)) % loop.length, loop.bars, keeping_,
                 loop.tempo, rate_};
        lending_.store(true, std::memory_order_release);
    }

    const int16_t *frame(const Loop &loop, int64_t at) const
    {
        at = at < 0 ? at + loop.length : at >= loop.length ? at - loop.length : at;
        if (at < loop.copied)
            return &store_[static_cast<size_t>(2 * at)];
        if (at >= loop.length - kFade)
            return &loop.seam[static_cast<size_t>(2 * (at - loop.length + kFade))];
        return &ring_[2 * wrap(loop.from + at)];
    }

    void read(const Loop &loop, double pos, float &left, float &right) const
    {
        const auto base = static_cast<int64_t>(pos);
        const double part = pos - static_cast<double>(base);
        constexpr float kScale = 1.0f / 32767.0f;
        if (part < 1e-9) {
            const int16_t *s = frame(loop, base);
            left = kScale * s[0];
            right = kScale * s[1];
            return;
        }
        const float phase = static_cast<float>(part) * Sinc::kPhases;
        const int p = std::min(static_cast<int>(phase), Sinc::kPhases - 1);
        const float t = phase - static_cast<float>(p);
        const float *a = &table_[static_cast<size_t>(p * kTaps)], *b = a + kTaps;
        const int64_t first = base - (kTaps / 2 - 1);
        std::array<int16_t, 2 * kTaps> gathered;
        const int16_t *s = gathered.data();
        if (first >= 0 && first + kTaps <= loop.copied)
            s = &store_[static_cast<size_t>(2 * first)];
        else
            for (int k = 0; k < kTaps; ++k)
                std::memcpy(&gathered[static_cast<size_t>(2 * k)], frame(loop, first + k), 4);
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < kTaps; ++k) {
            const float h = a[k] + t * (b[k] - a[k]);
            l += h * s[2 * k];
            r += h * s[2 * k + 1];
        }
        left = kScale * l;
        right = kScale * r;
    }

    std::vector<int16_t> ring_, store_;   // stereo
    Sinc::Table table_;
    std::array<Voice, 4> voices_{};
    std::array<Loop, 2> loops_{};
    int current_ = 0;
    bool caught_ = false;
    int held_ = -1, note_ = -1;
    int keeping_ = 0, wishes_ = 0;
    bool asked_ = false;   // and not lent yet
    Lent lent_;            // the other thread's while lending_
    std::atomic<bool> lending_{false};
    int64_t end_ = 0, filled_ = 0;
    double rate_ = 48000.0, tempo_ = 0.0, perFrame_ = 0.0, delay_ = 0.0;
    double beat_ = 0.0, next_ = 0.0, speed_ = 1.0;
};

} // namespace linkreceive
