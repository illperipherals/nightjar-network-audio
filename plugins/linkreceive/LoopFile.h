// SPDX-License-Identifier: GPL-2.0-or-later
// Writes a caught loop to a WAV file for Nightjar Drop. Knows nothing of Link or VST3. Not for an audio thread.
#pragma once

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace linkreceive {

/// What a user sees of a loop that is to be kept. Append only: hosts may keep the number.
enum class KeepStatus { None, Saving, Saved, NoCard, CannotWrite, CardFull };

struct LoopFile
{
    std::vector<int16_t> samples;   // stereo, from the first beat of a bar on
    int bars = 0;
    double tempo = 0.0, rate = 48000.0;
    std::string name, from;         // the channel, and the device it came from

    static constexpr uint64_t kKeepFree = 200'000'000;   // bytes to leave on the card
    static constexpr const char *kNews = "New";          // a file that says that there are loops to fetch

    /// The WAV file. Beside the audio it says what the loop is: chunk "acid" has its beats and tempo, as in the
    /// loops that programs exchange, and "LIST" its name and where it is from.
    std::vector<uint8_t> bytes() const
    {
        std::vector<uint8_t> out;
        const auto put = [&](uint32_t value, int size) {
            for (int i = 0; i < size; ++i)
                out.push_back(static_cast<uint8_t>(value >> (8 * i)));
        };
        const auto tag = [&](const char *id) { out.insert(out.end(), id, id + 4); };
        const auto real = [&](float value) {
            uint32_t bits = 0;
            memcpy(&bits, &value, 4);
            put(bits, 4);
        };
        const auto speed = static_cast<uint32_t>(rate + 0.5);
        const auto size = static_cast<uint32_t>(samples.size() * 2);
        out.reserve(size + 1024);
        tag("RIFF"); put(0, 4); tag("WAVE");
        tag("fmt "); put(16, 4); put(1, 2); put(2, 2); put(speed, 4); put(speed * 4, 4); put(4, 2); put(16, 2);
        tag("data"); put(size, 4);
        for (const int16_t sample : samples)
            put(static_cast<uint16_t>(sample), 2);
        // Kind (0: a loop), root note, two unknowns, beats, 4/4, tempo
        tag("acid"); put(24, 4); put(0, 4); put(60, 2); put(0x8000, 2); put(0, 4);
        put(static_cast<uint32_t>(bars * 4), 4); put(4, 2); put(4, 2); real(static_cast<float>(tempo));
        const size_t list = out.size();
        tag("LIST"); put(0, 4); tag("INFO");
        for (const auto &[id, text] : {std::pair{"INAM", &name}, std::pair{"IART", &from}}) {
            const auto length = static_cast<uint32_t>(std::min<size_t>(text->size(), 256));
            tag(id); put(length + 1, 4);
            out.insert(out.end(), text->begin(), text->begin() + length);
            out.insert(out.end(), length % 2 ? 1 : 2, uint8_t{0});   // its end, and to an even length
        }
        const auto fill = [&](size_t at, size_t value) {
            for (size_t i = 0; i < 4; ++i)
                out[at + i] = static_cast<uint8_t>(value >> (8 * i));
        };
        fill(list + 4, out.size() - list - 8);
        fill(4, out.size() - 8);
        return out;
    }

    /// Puts the file in the folder, whole or not at all, and then says that it is there.
    KeepStatus write(const std::string &folder) const
    {
        if (folder.empty())
            return KeepStatus::NoCard;
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error)
            return KeepStatus::CannotWrite;
        struct statvfs space{};
        if (statvfs(folder.c_str(), &space) == 0 && static_cast<uint64_t>(space.f_bavail) * space.f_frsize < kKeepFree)
            return KeepStatus::CardFull;
        const std::string path = freePath(folder), part = path + ".part";
        if (!save(part, bytes()) || rename(part.c_str(), path.c_str()) != 0) {
            const bool full = errno == ENOSPC;
            unlink(part.c_str());
            return full ? KeepStatus::CardFull : KeepStatus::CannotWrite;
        }
        save(folder + "/" + kNews, {});   // Drop also looks when it starts, so the loop isn't lost without it
        return KeepStatus::Saved;
    }

private:
    static std::string freePath(const std::string &folder)
    {
        static std::atomic<int> count{0};   // two Receives can keep a loop in the same second
        char stamp[32];
        const time_t now = time(nullptr);
        tm local{};
        localtime_r(&now, &local);
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H-%M-%S", &local);
        for (;;) {   // the device's clock may go back
            const std::string path = folder + "/Loop " + stamp + " " + std::to_string(++count) + ".wav";
            std::error_code error;
            if (!std::filesystem::exists(path, error))
                return path;
        }
    }

    static bool save(const std::string &path, const std::vector<uint8_t> &bytes)
    {
        const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (file < 0)
            return false;
        bool ok = true;
        for (size_t at = 0; ok && at < bytes.size();) {
            const ssize_t n = ::write(file, &bytes[at], bytes.size() - at);
            if (n > 0)
                at += static_cast<size_t>(n);
            else if (n == 0 || errno != EINTR)
                ok = false;
        }
        ok = ok && fdatasync(file) == 0;
        const int problem = errno;
        close(file);
        errno = problem;
        return ok;
    }
};

} // namespace linkreceive
