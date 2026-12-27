// SPDX-License-Identifier: GPL-2.0-or-later
// A whole drum kit: 16 senders at once, each named after a sound, and one peer that listens to all of them.
#include "../../linksend/LinkSender.h"
#include <ableton/LinkAudio.hpp>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>
using namespace std::chrono; using namespace std::chrono_literals;
int main()
{
    constexpr int kSends = 16, kFrames = 128, kSeconds = 10, kBlocks = kSeconds * 48000 / kFrames;
    int bad = 0; auto check = [&](bool ok, const char *what) { printf("%s %s\n", ok ? "ok    " : "FAILED", what); bad += !ok; };
    ableton::LinkAudio live(120, "Live"); live.enable(true); live.enableLinkAudio(true);
    std::vector<std::unique_ptr<linksend::LinkSender>> sends;
    for (int i = 0; i < kSends; ++i) {   // the longest names, and four times the same one
        auto &s = *sends.emplace_back(std::make_unique<linksend::LinkSender>());
        s.setFormat(48000, kFrames); s.setName(linksend::nameIndex(0, i < 4 ? 17 : 4 + i)); s.noteHostContext(0, true, 120); s.start(); s.setEnabled(true);
    }
    struct Heard { std::atomic<long> frames{0}, wrong{0}; }; std::vector<Heard> heard(kSends);
    std::vector<std::unique_ptr<ableton::LinkAudioSource>> sources; std::set<std::string> names;
    std::vector<std::vector<float>> tone; for (int i = 0; i < kSends; ++i) tone.emplace_back(kFrames, (i + 1) / 32.f);   // each its own level
    auto next = steady_clock::now(); double worst = 0;
    auto block = [&] { for (int i = 0; i < kSends; ++i) { const auto t = steady_clock::now(); sends[size_t(i)]->process(tone[size_t(i)].data(), tone[size_t(i)].data(), kFrames, 1.f); worst = std::max(worst, duration<double, std::micro>(steady_clock::now() - t).count()); }
        next += nanoseconds(2666667); std::this_thread::sleep_until(next); };
    for (int k = 0; k < 3000 && names.size() < kSends; ++k) { block(); names.clear(); for (auto &c : live.channels()) if (c.peerName == "Maschine+") names.insert(c.name); }
    check(names.size() == kSends, "all 16 channels are announced, each with a name of its own"); for (auto &n : names) printf("       %s\n", n.c_str());
    size_t slot = 0;
    for (auto &c : live.channels()) if (c.peerName == "Maschine+" && slot < heard.size()) {
        Heard &h = heard[slot++]; auto level = std::make_shared<int>(0);
        sources.push_back(std::make_unique<ableton::LinkAudioSource>(live, c.id, [&h, level](ableton::LinkAudioSource::BufferHandle b) {
            const int now = b.samples[0]; if (*level == 0) *level = now; h.wrong += now != *level; h.frames += long(b.info.numFrames); }));
    }
    for (int k = 0; k < 750; ++k) block();   // until all requests have arrived
    std::vector<long> before; for (auto &h : heard) before.push_back(h.frames);
    // A Send that has just been asked for also counts the last blocks before that, up to a twentieth of a second. Leave them out
    const auto skips = [&] { int n = 0; for (auto &s : sends) n += s->skipped(); return n; }; const int atStart = skips();
    worst = 0; for (int k = 0; k < kBlocks; ++k) block();
    long least = 1L << 60, most = 0, wrong = 0; for (size_t i = 0; i < heard.size(); ++i) { const long n = heard[i].frames - before[i]; least = std::min(least, n); most = std::max(most, n); wrong += heard[i].wrong; }
    printf("       frames per channel: %ld to %ld of %d, slowest process() %.0f us\n", least, most, kBlocks * kFrames, worst);
    check(least > kBlocks * kFrames * 0.99, "every channel arrives whole"); check(wrong == 0, "and no channel carries the audio of another");
    const int skipped = skips() - atStart; check(skipped < 100, "hardly a block skipped"); printf("       skipped: %d, and %d before that\n", skipped, atStart);
    sources.clear(); sends.clear(); puts(bad ? "many test FAILED" : "many test passed"); return bad;
}
