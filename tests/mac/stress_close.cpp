// Opens and closes many Link peers around the moment of Link's network rescan (every 5 s).
#include <ableton/LinkAudio.hpp>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <thread>
#include <vector>
using namespace std::chrono;
int main(int argc, char **argv)
{
    const int rounds = std::atoi(argv[1]), count = std::atoi(argv[2]); const bool polite = argc > 3;
    std::vector<std::thread> t; std::atomic<int> closed{0};
    for (int k = 0; k < count; ++k) t.emplace_back([&, k] {
        std::mt19937 g(k + 1);
        for (int r = 0; r < rounds; ++r) {
            auto l = std::make_unique<ableton::LinkAudio>(120., "Stress"); ableton::LinkAudioSink s(*l, "Stress", 256);
            const auto t0 = steady_clock::now(); l->enable(true); l->enableLinkAudio(true);
            std::this_thread::sleep_until(t0 + 5s + microseconds(int(g() % 6000) - 1000));
            if (polite) { l->enableLinkAudio(false); l->enable(false); }
            l.reset(); ++closed; } });
    for (auto &x : t) x.join(); printf("closed %d peers without a crash\n", closed.load());
}
