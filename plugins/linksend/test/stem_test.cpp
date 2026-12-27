// SPDX-License-Identifier: GPL-2.0-or-later
// Stem recorder: files that line up to the sample, late tracks, gaps, clock resets, and errors.
//   g++ -std=c++20 -pthread plugins/linksend/test/stem_test.cpp plugins/linksend/{StemRecorder,SoundColor}.cpp -o /tmp/stems && /tmp/stems
#include "../Stems.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

#include <unistd.h>

using namespace linksend;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

struct Wav { uint32_t rate = 0; std::vector<int32_t> left, right; bool good = false; };

static Wav readWav(const fs::path &path)
{
    std::ifstream f(path, std::ios::binary);
    const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    Wav wav;
    uint32_t size = 0, riff = 0;
    if (b.size() < 44)
        return wav;
    memcpy(&riff, &b[4], 4);
    memcpy(&wav.rate, &b[24], 4);
    memcpy(&size, &b[40], 4);
    wav.good = !memcmp(&b[0], "RIFF", 4) && !memcmp(&b[8], "WAVE", 4) && size + 44 == b.size() && riff + 8 == b.size();
    const auto get = [&](size_t at) { return static_cast<int32_t>((b[at] | b[at + 1] << 8 | b[at + 2] << 16) << 8) >> 8; };
    for (size_t i = 44; i + 6 <= b.size(); i += 6) {
        wav.left.push_back(get(i));
        wav.right.push_back(get(i + 3));
    }
    return wav;
}

// A block whose samples say which position they are for
static constexpr int kBlock = 128;
static float coded(int64_t position) { return static_cast<float>(position % 1000000 + 1) / 8388607.0f; }
static void push(StemTrack &track, int64_t position, int64_t clock)
{
    float left[kBlock], right[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        left[i] = coded(position + i);
        right[i] = -left[i];
    }
    track.push(left, right, kBlock, clock, 1.0f);
}

static bool waitFor(const StemRecorder &r, StemStatus status, std::chrono::milliseconds most = 5s)
{
    for (const auto end = std::chrono::steady_clock::now() + most; std::chrono::steady_clock::now() < end;) {
        if (r.status() == status)
            return true;
        std::this_thread::sleep_for(2ms);
    }
    return false;
}

static std::map<std::string, Wav> filesOf(const std::string &folder)
{
    std::map<std::string, Wav> files;
    for (const auto &entry : fs::directory_iterator(folder))
        files[entry.path().filename()] = readWav(entry.path());
    return files;
}

int main()
{
    const fs::path root = fs::temp_directory_path() / ("stem-test-" + std::to_string(getpid()));
    StemRecorder::Figures last;
    const auto options = [&](const char *name) {
        StemRecorder::Options o;
        o.folder = root / name;
        o.keepFree = 0;
        o.finished = [&](const StemRecorder::Figures &f) { last = f; };
        return o;
    };

    {   // Three tracks: one joins a block late, one much later, one loses blocks. One never plays.
        StemRecorder r(options("lined up"));
        auto a = r.add("Drums"), b = r.add("Bass: a/b"), c = r.add("Late"), idle = r.add("Idle");
        r.request(true);
        CHECK(waitFor(r, StemStatus::Recording));
        int64_t at = 5000000;
        for (int n = 0; n < 1500; ++n, at += kBlock) {
            push(*a, at, at);
            if (n >= 1 && (n < 700 || n >= 720))
                push(*b, at, at);
            if (n >= 1000)
                push(*c, at, at);
            std::this_thread::sleep_for(1ms);
        }
        r.request(false);
        CHECK(waitFor(r, StemStatus::Saved));
        const auto files = filesOf(last.folder);
        CHECK(files.size() == 3 && last.files == 3 && last.dropped == 0);
        CHECK(files.count("01 Drums.wav") && files.count("02 Bass_ a_b.wav") && files.count("03 Late.wav"));
        const int64_t first = 5000000 + kBlock;   // where both that play have a block
        for (const auto &[name, wav] : files) {
            CHECK(wav.good && wav.rate == 48000);
            CHECK(wav.left.size() == size_t{1499} * kBlock);
            size_t wrong = 0, silent = 0;
            for (size_t i = 0; i < wav.left.size(); ++i) {
                const auto expected = static_cast<int32_t>((first + static_cast<int64_t>(i)) % 1000000 + 1);
                silent += wav.left[i] == 0 && wav.right[i] == 0;
                wrong += wav.left[i] != 0 && (wav.left[i] != expected || wav.right[i] != -expected);
            }
            CHECK(wrong == 0);
            CHECK(silent == (name[1] == '1' ? 0u : name[1] == '2' ? 20u * kBlock : 999u * kBlock));
        }

        // A second take gets a folder of its own, also within the same second
        const std::string before = last.folder;
        r.request(true);
        CHECK(waitFor(r, StemStatus::Recording));
        for (int n = 0; n < 50; ++n, at += kBlock)
            push(*a, at, at);
        r.request(false);
        CHECK(waitFor(r, StemStatus::Saved));
        CHECK(last.folder != before && filesOf(last.folder).size() == 1);
    }
    {   // The clock goes back in the middle: nothing is lost
        StemRecorder r(options("reset"));
        auto a = r.add("A"), b = r.add("B");
        r.request(true);
        CHECK(waitFor(r, StemStatus::Recording));
        for (int n = 0; n < 1000; ++n) {
            const int64_t at = n * kBlock;
            for (auto *t : {a.get(), b.get()})
                push(*t, at, n < 500 ? at + 90000 : at - 500 * kBlock);
            std::this_thread::sleep_for(500us);
        }
        r.request(false);
        CHECK(waitFor(r, StemStatus::Saved));
        for (const auto &[name, wav] : filesOf(last.folder)) {
            CHECK(wav.good && wav.left.size() == size_t{1000} * kBlock);
            size_t wrong = 0;
            for (size_t i = 0; i < wav.left.size(); ++i)
                wrong += wav.left[i] != static_cast<int32_t>(i % 1000000 + 1);
            CHECK(wrong == 0);
        }
    }
    {   // More than the queue holds at once: silence instead, and the end is where it belongs
        StemRecorder r(options("too fast"));
        auto a = r.add("A");
        r.request(true);
        CHECK(waitFor(r, StemStatus::Recording));
        int64_t at = 0;
        for (int n = 0; n < 6000; ++n, at += kBlock)
            push(*a, at, at);
        std::this_thread::sleep_for(500ms);
        for (int n = 0; n < 10; ++n, at += kBlock)
            push(*a, at, at);
        r.request(false);
        CHECK(waitFor(r, StemStatus::Saved));
        CHECK(last.dropped > 0);
        const auto files = filesOf(last.folder);
        CHECK(files.size() == 1);
        for (const auto &[name, wav] : files) {
            CHECK(wav.left.size() == static_cast<size_t>(at));
            CHECK(wav.left.back() == static_cast<int32_t>((at - 1) % 1000000 + 1));
        }
    }
    {   // No card, a folder that can't be made, a full card, and the end of the recorder during a take
        StemRecorder none(StemRecorder::Options{});
        none.request(true);
        CHECK(waitFor(none, StemStatus::NoCard));

        std::ofstream(root / "file") << "x";
        StemRecorder refused(options("file"));
        refused.request(true);
        CHECK(waitFor(refused, StemStatus::CannotWrite));
        CHECK(refused.error() != 0);
        CHECK(!refused.requested());   // the button goes off by itself

        auto o = options("limit");
        o.longestFile = 48000 * 6 * 21;
        StemRecorder full(o);
        auto a = full.add("A");
        full.request(true);
        CHECK(waitFor(full, StemStatus::Recording));
        for (int64_t at = 0; at < 48000 * 8 && full.status() == StemStatus::Recording; at += kBlock) {
            push(*a, at, at);
            std::this_thread::sleep_for(2ms);
        }
        CHECK(waitFor(full, StemStatus::CardFull, 10s));
        for (const auto &[name, wav] : filesOf(last.folder))
            CHECK(wav.good && wav.left.size() > 48000);
    }
    {
        {
            StemRecorder r(options("ended"));
            auto a = r.add("A");
            r.request(true);
            CHECK(waitFor(r, StemStatus::Recording));
                for (int64_t at = 0; at < 10 * kBlock; at += kBlock)
                push(*a, at, at);
            r.remove(a);
        }
        for (const auto &[name, wav] : filesOf(last.folder))
            CHECK(wav.good && wav.left.size() == size_t{10} * kBlock);
    }
    {   // Another project is opened during a take: it ends, and the tempo is in its name
        StemRecorder r(options("project"));
        auto a = r.add("Old");
        r.setTempo(92.54);
        r.request(true);
        CHECK(waitFor(r, StemStatus::Recording));
        for (int64_t at = 0; at < 10 * kBlock; at += kBlock)
            push(*a, at, at);
        auto b = r.add("New");
        std::this_thread::sleep_for(500ms);
        CHECK(r.status() == StemStatus::Recording);
        r.remove(a);
        CHECK(waitFor(r, StemStatus::Saved) && !r.requested());
        CHECK(last.folder.ends_with(" 92.5 BPM") && filesOf(last.folder).size() == 1);
    }
    const auto startOfClock = std::chrono::steady_clock::now();
    size_t runs = 0, bad = 0;
    // Many short runs: Sends that begin or come back in the same moment as others move the clock
    for (; std::chrono::steady_clock::now() - startOfClock < 6s; ++runs) {   // The shared clock: any order within a cycle, on several threads at once, a Send that comes later or pauses
        StemClock clock;
        constexpr int kSends = 5, kCycles = 300;
        const int64_t length = 2666667;
        std::array<StemClock::Hand, kSends> hands;
        std::vector<std::array<int64_t, kSends>> at(kCycles);
        std::array<std::atomic<int>, 2> turn{};
        const auto half = [&](int which) {
            unsigned random = 7 + static_cast<unsigned>(which);
            for (int n = 0; n < kCycles; ++n) {
                while (turn[static_cast<size_t>(1 - which)].load() < n) {}   // the end of the cycle before
                std::array<int, 3> mine = which ? std::array{3, 4, 4} : std::array{0, 1, 2};
                random = random * 1103515245 + 12345;
                if (random >> 20 & 1)
                    std::swap(mine[0], mine[1]);
                for (int k = 0; k < (which ? 2 : 3); ++k) {
                    const int s = mine[static_cast<size_t>(k)];
                    at[static_cast<size_t>(n)][static_cast<size_t>(s)] = -1;
                    auto &hand = hands[static_cast<size_t>(s)];
                    if ((s == 1 && n < 50) || (s == 4 && n % 20 > 15)) {
                        hand = {};
                        continue;
                    }
                    // Stopped, then playing with a project time that is a sample off at times, as
                    // on the Maschine+, and jumps back in a loop
                    const int64_t project = n % 200 < 120 ? 0 : (n % 200 - 120) % 35 * kBlock + n % 3;
                    at[static_cast<size_t>(n)][static_cast<size_t>(s)] =
                        clock.tick(hand, kBlock, project, 1000000000 + n * length + 20000 * k, 48000);
                }
                turn[static_cast<size_t>(which)].store(n + 1);
            }
        };
        std::thread other([&] { half(1); });
        half(0);
        other.join();
        size_t wrong = 0;
        for (size_t n = 0; n < at.size(); ++n)
            for (int64_t p : at[n])
                wrong += p >= 0 && p != at[0][0] + static_cast<int64_t>(n) * kBlock;
        bad += wrong > 0;
    }
    CHECK(bad == 0);
    printf("clock: %zu runs, %zu wrong\n", runs, bad);
    {   // Two that disagree, because the host was slow when the second one came, agree once it plays
        StemClock clock;
        StemClock::Hand a, b;
        clock.tick(a, kBlock, 0, 1000000000, 48000);
        clock.tick(b, kBlock, 0, 1002000000, 48000);
        CHECK(a.at != b.at);
        for (int n = 1; n < 5; ++n) {
            clock.tick(a, kBlock, n * kBlock, 1000000000 + n * 2666667, 48000);
            clock.tick(b, kBlock, n * kBlock, 1002000000 + n * 2666667, 48000);
            CHECK(a.at == b.at);
        }
    }
    fs::remove_all(root);
    printf(failures ? "%d failed\n" : "Stem recorder: all passed\n", failures);
    return failures != 0;
}
