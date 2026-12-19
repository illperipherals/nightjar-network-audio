// SPDX-License-Identifier: GPL-2.0-or-later
// Headless Link Audio test peer. Sets the session tempo only with --tempo-at, never the transport.
//   link_audio_probe list    [--seconds S]
//   link_audio_probe send    [--seconds S] [--name N] [--rate R] [--block B] [--bpm T]
//                           [--beat-clicks 1]  clicks on the beats instead of each half second
//                           [--tempo-at S --tempo T]  changes the session's tempo after S seconds
//   link_audio_probe receive [--seconds S] [--match TEXT] [--out PREFIX] [--bpm T] [--wait S]
// send: left = 440 Hz tone at -12 dB plus a click each half second,
//       right = a 16-bit sample counter, so a receiver can prove that no frame is lost.
#include <ableton/LinkAudio.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono;
using Info = ableton::LinkAudioSource::BufferHandle::Info;

struct Row { int64_t arrival; Info info; };

static double pct(std::vector<double> v, double p)
{
  if (v.empty()) return NAN;
  std::sort(v.begin(), v.end());
  return v[std::min(v.size() - 1, size_t(p * double(v.size() - 1) + 0.5))];
}

static void writeWav(const std::string& path, const std::vector<int16_t>& s, uint32_t ch, uint32_t rate)
{
  std::ofstream f(path, std::ios::binary);
  auto put = [&](uint32_t v, int n) { f.write(reinterpret_cast<const char*>(&v), n); };
  const auto bytes = uint32_t(s.size() * 2);
  f.write("RIFF", 4); put(36 + bytes, 4); f.write("WAVEfmt ", 8); put(16, 4); put(1, 2);
  put(ch, 2); put(rate, 4); put(rate * ch * 2, 4); put(ch * 2, 2); put(16, 2);
  f.write("data", 4); put(bytes, 4);
  f.write(reinterpret_cast<const char*>(s.data()), bytes);
}

int main(int argc, char** argv)
{
  setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc < 2) { fprintf(stderr, "usage: link_audio_probe list|send|receive [options]\n"); return 1; }
  const std::string mode = argv[1];
  std::map<std::string, std::string> opt;
  for (int i = 2; i + 1 < argc; i += 2) opt[argv[i]] = argv[i + 1];
  auto num = [&](const char* k, double d) { return opt.count(k) ? std::stod(opt[k]) : d; };
  auto str = [&](const char* k, const char* d) { return opt.count(k) ? opt[k] : std::string(d); };
  const double seconds = num("--seconds", 10);

  ableton::LinkAudio link(num("--bpm", 120), "probe-" + mode);
  link.enable(true);
  link.enableLinkAudio(true);
  const auto start = steady_clock::now();
  auto elapsed = [&] { return duration<double>(steady_clock::now() - start).count(); };
  auto tempo = [&] { return link.captureAppSessionState().tempo(); };

  if (mode == "list") {
    while (elapsed() < seconds) std::this_thread::sleep_for(100ms);
    printf("peers=%zu tempo=%.3f\n", link.numPeers(), tempo());
    for (auto& c : link.channels()) printf("channel \"%s\" from \"%s\"\n", c.name.c_str(), c.peerName.c_str());
    return 0;
  }

  if (mode == "send") {
    const double rate = num("--rate", 48000);
    const size_t block = size_t(num("--block", 128));
    ableton::LinkAudioSink sink(link, str("--name", "probe tone"), block * 2);
    const bool beatClicks = num("--beat-clicks", 0) > 0;
    double tempoAt = num("--tempo-at", 0);
    uint64_t n = 0, committed = 0, idle = 0;
    const auto t0 = link.clock().micros();
    double nextReport = 1;
    while (elapsed() < seconds) {
      const auto blockTime = t0 + microseconds(llround(double(n) * 1e6 / rate));
      const auto now = link.clock().micros();
      if (blockTime > now) std::this_thread::sleep_for(blockTime - now);
      if (tempoAt > 0 && elapsed() > tempoAt) {
        tempoAt = 0;
        auto s = link.captureAppSessionState();
        s.setTempo(num("--tempo", 120), link.clock().micros());
        link.commitAppSessionState(s);
      }
      auto state = link.captureAudioSessionState();
      {
        ableton::LinkAudioSink::BufferHandle h(sink);
        if (h) {
          const double b0 = state.beatAtTime(blockTime, 4.);
          for (size_t i = 0; i < block; ++i) {
            const uint64_t k = n + i;
            bool click = k % uint64_t(rate / 2) == 0;
            if (beatClicks) {
              const double b = b0 + double(i) * state.tempo() / 60. / rate, d = state.tempo() / 60. / rate;
              click = std::floor(b) != std::floor(b - d);
            }
            h.samples[2 * i] = click ? 29490 : int16_t(std::lround(8231 * std::sin(2 * M_PI * 440 * double(k % uint64_t(rate)) / rate)));
            h.samples[2 * i + 1] = int16_t(uint16_t(k));
          }
          if (h.commit(state, state.beatAtTime(blockTime, 4.), 4., block, 2, uint32_t(rate))) ++committed;
        } else ++idle;
      }
      n += block;
      if (elapsed() > nextReport) {
        printf("t=%.0f peers=%zu tempo=%.3f committed=%llu idle=%llu\n", nextReport, link.numPeers(), state.tempo(),
               (unsigned long long)committed, (unsigned long long)idle);
        nextReport += 5;
      }
    }
    printf("done committed=%llu idle=%llu\n", (unsigned long long)committed, (unsigned long long)idle);
    return 0;
  }

  if (mode == "receive") {
    const auto match = str("--match", "");
    std::optional<ableton::LinkAudio::Channel> ch;
    while (!ch && elapsed() < num("--wait", 20)) {
      for (auto& c : link.channels())
        if (c.name.find(match) != std::string::npos && !ch) ch = c;
      std::this_thread::sleep_for(10ms);
    }
    if (!ch) { printf("no matching channel; peers=%zu\n", link.numPeers()); return 2; }
    const double tFound = elapsed();
    printf("channel \"%s\" from \"%s\" found after %.2f s, tempo=%.3f\n", ch->name.c_str(), ch->peerName.c_str(), tFound, tempo());

    std::mutex m;
    std::vector<Row> rows; std::vector<int16_t> pcm;
    rows.reserve(size_t(seconds * 1200)); pcm.reserve(size_t(seconds * 96000 + 96000));
    auto clock = link.clock();
    auto source = std::make_unique<ableton::LinkAudioSource>(link, ch->id, [&](ableton::LinkAudioSource::BufferHandle b) {
      std::lock_guard<std::mutex> l(m);
      rows.push_back({clock.micros().count(), b.info});
      pcm.insert(pcm.end(), b.samples, b.samples + b.info.numFrames * b.info.numChannels);
    });
    double tmin = 1e9, tmax = 0, first = -1;
    const double end = elapsed() + seconds;
    while (elapsed() < end) {
      std::this_thread::sleep_for(20ms);
      const double t = tempo(); tmin = std::min(tmin, t); tmax = std::max(tmax, t);
      if (first < 0) { std::lock_guard<std::mutex> l(m); if (!rows.empty()) first = elapsed(); }
    }
    source.reset();
    std::this_thread::sleep_for(100ms);
    std::lock_guard<std::mutex> l(m);
    if (rows.empty()) { printf("subscribed, but received no audio\n"); return 3; }

    const auto state = link.captureAppSessionState();
    std::vector<double> lat, gap;
    uint64_t lost = 0, reordered = 0, foreign = 0, frames = 0;
    std::ofstream csv(str("--out", "probe") + ".csv");
    csv << "arrival_us,count,frames,rate,channels,tempo,session_beat,delay_ms\n";
    for (size_t i = 0; i < rows.size(); ++i) {
      const auto& r = rows[i]; frames += r.info.numFrames;
      double d = NAN;
      if (auto b = r.info.beginBeats(state, 4.)) {
        d = double(r.arrival - state.timeAtBeat(*b, 4.).count()) / 1000.;
        lat.push_back(d);
      } else ++foreign;
      if (i) {
        const auto dc = int64_t(r.info.count) - int64_t(rows[i - 1].info.count);
        if (dc > 1) lost += uint64_t(dc - 1); else if (dc < 1) ++reordered;
        gap.push_back(double(r.arrival - rows[i - 1].arrival) / 1000.);
      }
      csv << r.arrival << ',' << r.info.count << ',' << r.info.numFrames << ',' << r.info.sampleRate << ','
          << r.info.numChannels << ',' << r.info.tempo << ',' << r.info.sessionBeatTime << ',' << d << '\n';
    }
    const auto& f = rows.front().info;
    writeWav(str("--out", "probe") + ".wav", pcm, uint32_t(f.numChannels), f.sampleRate);
    printf("join: subscribe to first audio %.0f ms\n", (first - tFound) * 1000);
    printf("format: %u Hz, %zu ch, first packet %zu frames\n", f.sampleRate, f.numChannels, f.numFrames);
    printf("buffers=%zu lost=%llu reordered=%llu other_session=%llu audio=%.2f s\n", rows.size(),
           (unsigned long long)lost, (unsigned long long)reordered, (unsigned long long)foreign, double(frames) / f.sampleRate);
    printf("delay ms: min %.2f median %.2f p95 %.2f p99 %.2f max %.2f\n", pct(lat, 0), pct(lat, .5), pct(lat, .95), pct(lat, .99), pct(lat, 1));
    printf("arrival gap ms: median %.2f p99 %.2f max %.2f\n", pct(gap, .5), pct(gap, .99), pct(gap, 1));
    printf("tempo min %.3f max %.3f\n", tmin, tmax);
    return 0;
  }
  fprintf(stderr, "unknown mode\n");
  return 1;
}
