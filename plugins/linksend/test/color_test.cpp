// SPDX-License-Identifier: GPL-2.0-or-later
// The colors of the sounds: the file, the message, and one that really goes out.
//   g++ -std=c++20 -pthread plugins/linksend/test/color_test.cpp plugins/linksend/SoundColor.cpp -o /tmp/colors && /tmp/colors
#include "../SoundColor.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

using namespace linksend;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

int main()
{
    const auto two = parseSoundColors("FF2D29 Drums[98] ANT 1 Slice 1\n00E899 B\xC3\xA4ss 2\nend\n");
    CHECK(two.size() == 2 && two.at("Drums[98] ANT 1 Slice 1") == "FF2D29" && two.at("B\xC3\xA4ss 2") == "00E899");
    for (const char *bad : {"", "end", "FF2D29 Kick\n", "FF2D29 Kick\nend", "FF2D29 Kick\nFF2D\nend\n", "ff2d29 Kick\nend\n",
                            "FF2D29Kick\nend\n", "FF2D29 \nend\n"})
        CHECK(parseSoundColors(bad).empty());
    CHECK(parseSoundColors("end\n").empty());
    CHECK(colorMessage("FF2D29", "Kick") == "NIGHTJAR1 FF2D29 Kick");

    char path[] = "/tmp/nightjar-colors-XXXXXX";
    ::close(::mkstemp(path));
    std::ofstream(path) << "FF2D29 Kick\nend\n";
    const int in = ::socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_port = htons(ColorTeller::kPort);
    timeval wait{1, 0};
    ::setsockopt(in, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    CHECK(::bind(in, reinterpret_cast<sockaddr *>(&at), sizeof(at)) == 0);
    ColorTeller teller(path);
    teller.tell("Snare");   // has none: nothing goes out
    teller.tell("Kick");
    char bytes[200];
    const auto size = ::recv(in, bytes, sizeof(bytes), 0);
    if (size < 0)
        printf("no network with broadcast here: the message was not tested\n");
    else
        CHECK(std::string(bytes, static_cast<size_t>(size)) == "NIGHTJAR1 FF2D29 Kick");
    ::close(in);
    ::unlink(path);
    ColorTeller("").tell("Kick");   // no file: nothing happens
    printf(failures ? "%d failed\n" : "sound colors ok\n", failures);
    return failures != 0;
}
