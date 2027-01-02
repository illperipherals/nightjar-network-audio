// SPDX-License-Identifier: GPL-2.0-or-later
// A sound is muted in the mixer's file while a receiver listens to its Send: the channel stays, silence goes out, and
// the level that the mixer reads follows. In real time, over the network code. Takes about 15 seconds.
#include "../../linksend/LinkSender.h"
#include "../LinkReceiver.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>
using namespace std::chrono; using namespace std::chrono_literals;
using RS = linkreceive::Status; using SS = linksend::Status;
static int bad = 0;
int main()
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    char folder[] = "/tmp/nightjar-mute-XXXXXX"; if (!::mkdtemp(folder)) return 1;
    const std::string in = std::string(folder) + "/in", out = std::string(folder) + "/out";
    int count = 0;
    const auto say = [&](const std::string &body) { std::ofstream(in) << "nightjar 1 " << ++count << "\n" << body << "end\n"; };
    const auto level = [&] { std::ifstream f(out); int n = 0, left = -1, right = -1; f >> n >> left >> right; return left; };
    linksend::LinkSender tx; linkreceive::LinkReceiver rx;
    tx.setBoard(std::make_shared<linksend::SendBoard>(in, out)); tx.setName(1);
    tx.setFormat(48000, 128); rx.setFormat(48000); tx.start(); rx.start();
    rx.pin(1, {"Maschine+", "Drums"}); rx.setSlot(1); tx.setEnabled(true); rx.setEnabled(true);
    const auto t0 = steady_clock::now(); long k = 0; float s[128], l[128], r[128], peak = 0, last = 0, jump = 0;
    const auto until = [&](const char *what, double limit, std::function<bool()> ok, double hold = 0) {
        const long start = k; long since = -1;
        while (true) {
            std::this_thread::sleep_until(t0 + nanoseconds(k++ * 2666667L));
            for (int i = 0; i < 128; ++i) s[i] = 0.3f * std::sin(float(k * 128 + i) * 0.05f);
            tx.noteHostContext(0, true, 120); rx.setHostTempo(120); rx.setSlot(1);
            tx.process(s, s, 128, 0.5f); rx.process(l, r, 128, 0.2, linkreceive::Align::Time);
            peak *= 0.95f; for (float v : l) { peak = std::max(peak, std::fabs(v)); jump = std::max(jump, std::fabs(v - last)); last = v; }
            if (ok()) { if (since < 0) since = k; } else since = -1;
            if (since >= 0 && (k - since) / 375. >= hold) { printf("%5.1fs ok    %s (%.2fs)\n", k / 375., what, (k - start) / 375.); return; }
            if ((k - start) / 375. > limit) { printf("%5.1fs FAILED %s: peak %.3f level %d tx %d rx %d\n", k / 375., what, peak, level(), int(tx.status()), int(rx.status())); ++bad; return; }
        } };
    until("plays without a word from the mixer", 12, [&] { return tx.status() == SS::Sending && std::fabs(peak - 0.15f) < 0.02f; }, 1);
    jump = 0; say("levels\nmuted Snare\n");
    until("the mixer reads what goes out, after Send Level", 1, [&] { return std::abs(level() - 165) <= 3; }, 0.5);
    say("levels\nmuted Drums\n");
    until("muted: silence, and the channel stays", 1.5, [&] { return tx.muted() && peak < 0.001f && level() == 999 && tx.status() == SS::Sending; }, 1);
    say("levels\n");
    until("and back", 1.5, [&] { return !tx.muted() && std::fabs(peak - 0.15f) < 0.02f && std::abs(level() - 165) <= 3; }, 1);
    // the sine alone moves by 0.0075 a sample
    printf("       largest step between two samples: %.4f\n", jump); if (jump > 0.02f) { puts("FAILED it clicks (or this computer was late)"); ++bad; }
    say("muted Drums\n"); until("muted again", 1.5, [&] { return tx.muted(); });
    tx.setEnabled(false); until("off", 3, [&] { return tx.status() == SS::Off; }); tx.setEnabled(true);
    until("switched on while muted: nothing gets out", 4, [&] { return tx.status() == SS::Sending; }, 1.5);
    if (peak > 0.001f) { puts("FAILED it got out"); ++bad; }
    tx.stop(); rx.stop(); std::filesystem::remove_all(folder);
    puts(bad ? "mute test FAILED" : "mute test passed"); return bad;
}
