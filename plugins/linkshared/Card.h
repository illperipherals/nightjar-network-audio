// SPDX-License-Identifier: GPL-2.0-or-later
// Where the plug-ins put files on the card.
#pragma once

#include <string>

#include <dlfcn.h>

namespace linkshared {

/// The plug-in runs from <card>/Native Instruments/VST: the path of a file or folder beside that one. Empty: no card
inline std::string besideVst(const char *name)
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&besideVst), &info) || !info.dli_fname)
        return {};
    const std::string path = info.dli_fname;
    const auto at = path.rfind("/VST/");
    return at == std::string::npos ? std::string() : path.substr(0, at) + "/" + name;
}

} // namespace linkshared
