// SPDX-License-Identifier: GPL-2.0-or-later
#include "SoundColor.h"

#include <cstdio>

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace linksend {

SoundColors parseSoundColors(std::string_view file)
{
    constexpr std::string_view kDigits = "0123456789ABCDEF";
    SoundColors colors;
    while (true) {
        const size_t end = file.find('\n');
        if (end == file.npos)
            return {};
        const std::string_view line = file.substr(0, end);
        file.remove_prefix(end + 1);
        if (line == "end")
            return colors;
        const auto color = line.substr(0, 6);
        if (line.size() < 8 || line[6] != ' ' || color.find_first_not_of(kDigits) != color.npos)
            return {};
        colors.insert_or_assign(std::string(line.substr(7)), std::string(color));
    }
}

std::string colorMessage(const std::string &color, const std::string &name) { return "NIGHTJAR1 " + color + " " + name; }

ColorTeller::~ColorTeller()
{
    if (socket_ >= 0)
        ::close(socket_);
}

void ColorTeller::read()
{
    const auto now = std::chrono::steady_clock::now();
    if (readAt_.time_since_epoch().count() != 0 && now - readAt_ < kEvery)
        return;
    readAt_ = now;
    std::FILE *file = file_.empty() ? nullptr : std::fopen(file_.c_str(), "rb");
    if (!file) {
        colors_.clear();
        return;
    }
    std::string bytes(32768, '\0');
    bytes.resize(std::fread(bytes.data(), 1, bytes.size(), file));
    std::fclose(file);
    if (auto colors = parseSoundColors(bytes); !colors.empty() || bytes == "end\n")
        colors_ = std::move(colors);   // else it is being written: the next time, then
}

void ColorTeller::tell(const std::string &name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    read();
    const auto it = colors_.find(name);
    if (it == colors_.end())
        return;
    if (socket_ < 0) {
        socket_ = ::socket(AF_INET, SOCK_DGRAM, 0);
        const int on = 1;
        if (socket_ < 0 || ::setsockopt(socket_, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) != 0
            || ::fcntl(socket_, F_SETFL, O_NONBLOCK) != 0 || ::fcntl(socket_, F_SETFD, FD_CLOEXEC) != 0)
            return;
    }
    const std::string message = colorMessage(it->second, name);
    ifaddrs *all = nullptr;
    if (::getifaddrs(&all) != 0)
        return;
    for (const ifaddrs *i = all; i; i = i->ifa_next) {
        constexpr unsigned kWanted = IFF_UP | IFF_BROADCAST;
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & (kWanted | IFF_LOOPBACK)) != kWanted
            || !i->ifa_broadaddr)
            continue;
        sockaddr_in to = *reinterpret_cast<const sockaddr_in *>(i->ifa_broadaddr);
        to.sin_port = htons(kPort);
        // One that gets lost comes again
        (void)!::sendto(socket_, message.data(), message.size(), 0, reinterpret_cast<const sockaddr *>(&to), sizeof(to));
    }
    ::freeifaddrs(all);
}

} // namespace linksend
