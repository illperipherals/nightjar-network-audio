// SPDX-License-Identifier: GPL-2.0-or-later
// What the mixer tells the Sends, and what they tell it.
//   g++ -std=c++20 -pthread plugins/linksend/test/board_test.cpp -o /tmp/board && /tmp/board
#include "../SendBoard.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <unistd.h> // mkdtemp on a Mac

using namespace linksend;
using namespace std::chrono_literals;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static std::string load(const std::string &path)
{
    std::ostringstream all;
    all << std::ifstream(path).rdbuf();
    return all.str();
}

int main()
{
    const auto two = parseMixerWord("nightjar 1 7\nlevels\nmuted Drums[98] ANT 1\nmuted end\nend\n");
    CHECK(two.valid && two.levels && two.count == "7" && two.muted.size() == 2 && two.muted.contains("end"));
    CHECK(parseMixerWord("nightjar 1 7\nend\n").valid && !parseMixerWord("nightjar 1 7\nend\n").levels);
    for (const char *bad : {"", "end\n", "nightjar 1 7\n", "nightjar 1 7\nmuted Kick\n", "nightjar 1 7\nmuted Kick\nend",
                            "nightjar 2 7\nend\n", "nightjar 1 7\nwhat\nend\n"})
        CHECK(!parseMixerWord(bad).valid);

    char folder[] = "/tmp/nightjar-board-XXXXXX";
    CHECK(::mkdtemp(folder));
    const std::string in = std::string(folder) + "/in", out = std::string(folder) + "/out";
    const auto say = [&](const char *text) { std::ofstream(in) << text; };
    auto now = SendBoard::Clock::time_point{} + 1h;
    SendBoard board(in, out);
    const auto kick = [&](float l = 0, float r = 0) { return board.tell("Kick", l, r, now += 50ms); };

    CHECK(!kick(1));                                   // no mixer: nothing is muted or written
    CHECK(!std::filesystem::exists(out));
    say("nightjar 1 1\nmuted Kick\nend\n");
    CHECK(kick());
    CHECK(!board.tell("Snare", 0, 0, now));
    CHECK(!std::filesystem::exists(out));              // the mixer doesn't show
    say("nightjar 1 2\nmuted Ki");                     // half written: as before
    CHECK(kick());
    say("nightjar 1 3\nlevels\nend\n");
    CHECK(!kick(1.0f, 0.5f));
    CHECK(load(out) == "1\n0 60 Kick\n999 999 Snare\nend\n");
    board.tell("Snare", 0.1f, 0, now);                 // between two writings: kept for the next
    kick(2.0f);
    CHECK(load(out) == "2\n0 999 Kick\n200 999 Snare\nend\n");
    kick();
    CHECK(load(out) == "3\n999 999 Kick\n999 999 Snare\nend\n");
    now += 2s;                                         // the Snare is off
    kick();
    CHECK(load(out) == "4\n999 999 Kick\nend\n" || load(out) == "4\n999 999 Kick\n999 999 Snare\nend\n");
    kick();
    CHECK(load(out) == "5\n999 999 Kick\nend\n");

    say("nightjar 1 4\nmuted Kick\nend\n");            // a mute holds while Maschine is busy, but not for good
    CHECK(kick());
    now += 20s;
    CHECK(kick());
    now += 11s;
    CHECK(!kick());
    say("nightjar 1 5\nmuted Kick\nend\n");
    CHECK(kick());

    SendBoard none("", "");
    CHECK(!none.tell("Kick", 1, 1, now));
    std::filesystem::remove_all(folder);
    printf(failures ? "%d failed\n" : "mixer board ok\n", failures);
    return failures != 0;
}
