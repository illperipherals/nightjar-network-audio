// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace nightjar {

struct Network
{
    static void start();   // connects with the saved Wi-Fi, if there is one, and stays connected
    static bool setWifi(const std::string &name, const std::string &password);   // saves it and connects
    static bool hasWifi();
    static std::string address();   // empty while there is none
    static int signal();            // dBm, 0 if unknown

    static inline std::atomic<uint32_t> connections{0};   // counts up with every address that it gets
};

} // namespace nightjar
