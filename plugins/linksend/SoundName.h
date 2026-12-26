// SPDX-License-Identifier: GPL-2.0-or-later
// The exact name of a sound, such as "OpenHH Resonate 2". Maschine does not tell a plug-in where it is,
// but its scripts know. The network mixer's "Send this Group" writes the name of the sound to a file
// just before it adds a Send there, and takes the file away when the Send has the name.
#pragma once

#include "LinkSender.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace linksend {

/// A name belongs to one step of Sound Name and shows in its place, so another name is a turn away.
struct SoundName
{
    int step = 0;       // of kSoundNames; 0: there is no name
    std::string text;   // UTF-8
    bool operator==(const SoundName &) const = default;
};

inline constexpr size_t kLongestName = 60;   // bytes

/// The start of `text` as valid UTF-8 without control characters or spaces at its ends.
inline std::string cleanName(std::string_view text)
{
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        // Up to three bytes: more don't fit in one UTF-16 unit, and Maschine's font has none of them
        size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : 0;
        for (size_t k = 1; k < n; ++k)
            if (i + k >= text.size() || (static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80)
                n = 0;
        if (n == 3) {   // too long a form of a shorter one, or half of a pair
            const auto d = static_cast<unsigned char>(text[i + 1]);
            if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d >= 0xA0))
                n = 0;
        }
        const std::string_view piece = n == 0 ? "?" : c < 32 || c == 127 ? " " : text.substr(i, n);
        if (out.size() + piece.size() > kLongestName)
            break;
        if (piece != " " || !out.empty())
            out += piece;
        i += n == 0 ? 1 : n;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

/// What cleanName() returned, as UTF-16. At most `room` units with the zero at the end.
template <class Char> void toUtf16(const std::string &text, Char *out, size_t room)
{
    size_t n = 0;
    for (size_t i = 0; i < text.size() && n + 1 < room;) {
        const auto at = [&](size_t k) { return static_cast<unsigned>(static_cast<unsigned char>(text[i + k])); };
        const size_t length = at(0) < 0x80 ? 1 : at(0) < 0xE0 ? 2 : 3;
        out[n++] = static_cast<Char>(length == 1 ? at(0) : length == 2 ? (at(0) & 0x1F) << 6 | (at(1) & 0x3F)
                                                                       : (at(0) & 0x0F) << 12 | (at(1) & 0x3F) << 6 | (at(2) & 0x3F));
        i += length;
    }
    out[n] = 0;
}

/// The file has two lines: the name from kSoundNames that Sound Name is going to be turned to, and the
/// exact one. No name if it is anything else.
inline SoundName parseSoundName(std::string_view file)
{
    const size_t first = file.find('\n'), second = first == file.npos ? first : file.find('\n', first + 1);
    if (second == file.npos)   // the end of the line says that it was written to the end
        return {};
    const std::string text = cleanName(file.substr(first + 1, second - first - 1));
    for (size_t i = 1; i < kSoundNames.size() && !text.empty(); ++i)
        if (file.substr(0, first) == kSoundNames[i])
            return {static_cast<int>(i), text};
    return {};
}

/// Not real-time. No name if there is no file.
inline SoundName readSoundName(const std::string &path)
{
    std::FILE *file = path.empty() ? nullptr : std::fopen(path.c_str(), "rb");
    if (!file)
        return {};
    char bytes[512];
    const size_t size = std::fread(bytes, 1, sizeof(bytes), file);
    std::fclose(file);
    return parseSoundName({bytes, size});
}

} // namespace linksend
