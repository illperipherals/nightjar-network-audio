// SPDX-License-Identifier: GPL-2.0-or-later
#include "StemRecorder.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <optional>

#include <fcntl.h>
#include <pthread.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace linksend {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
constexpr size_t kFrameBytes = 6;   // stereo, 24 bits
constexpr size_t kHeaderBytes = 44;
constexpr auto kPause = 200ms;      // between two rounds of writing
constexpr auto kSaveEvery = 5s;     // each track; what a power cut can cost
constexpr auto kGather = 300ms;     // how long a take waits for all tracks before it begins

double msSince(Clock::time_point begin) { return std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }

void put24(uint8_t *out, float sample)
{
    const float limited = std::clamp(std::isfinite(sample) ? sample : 0.0f, -1.0f, 1.0f);
    const auto value = static_cast<int32_t>(std::lrint(static_cast<double>(limited) * 8388607.0));
    out[0] = static_cast<uint8_t>(value);
    out[1] = static_cast<uint8_t>(value >> 8);
    out[2] = static_cast<uint8_t>(value >> 16);
}

void wavHeader(uint8_t *h, uint32_t dataBytes, uint32_t rate)
{
    const auto put = [&](size_t at, uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            h[at + static_cast<size_t>(i)] = static_cast<uint8_t>(value >> (8 * i));
    };
    memcpy(h, "RIFF", 4);
    put(4, dataBytes + 36, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    put(16, 16, 4);
    put(20, 1, 2);   // PCM
    put(22, 2, 2);
    put(24, rate, 4);
    put(28, rate * static_cast<uint32_t>(kFrameBytes), 4);
    put(32, kFrameBytes, 2);
    put(34, 24, 2);
    memcpy(h + 36, "data", 4);
    put(40, dataBytes, 4);
}

bool writeAll(int fd, const uint8_t *bytes, size_t size, off_t at)
{
    while (size > 0) {
        const ssize_t n = pwrite(fd, bytes, size, at);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            if (n == 0)
                errno = EIO;
            return false;
        }
        bytes += n;
        size -= static_cast<size_t>(n);
        at += n;
    }
    return true;
}

/// Without the characters that FAT and exFAT refuse.
std::string fileName(std::string name)
{
    for (char &c : name)
        if (static_cast<unsigned char>(c) < 32 || strchr("\\/:*?\"<>|", c))
            c = '_';
    return name;
}
} // namespace

void StemTrack::push(const float *left, const float *right, int frames, int64_t position, float gain)
{
    inPush_.store(true, std::memory_order_seq_cst);
    if (Queue *q = queue_.load(std::memory_order_seq_cst); q && frames > 0) {
        const uint64_t at = q->written.load(std::memory_order_relaxed);
        const uint32_t block = q->blocksWritten.load(std::memory_order_relaxed);
        const auto count = static_cast<uint32_t>(frames);
        if (at + count - q->read.load(std::memory_order_acquire) > kFrames
            || block - q->blocksRead.load(std::memory_order_acquire) >= kBlocks) {
            q->dropped.fetch_add(count, std::memory_order_relaxed);
        } else {
            for (uint32_t i = 0; i < count; ++i) {
                const size_t slot = static_cast<size_t>((at + i) % kFrames) * 2;
                q->samples[slot] = left[i] * gain;
                q->samples[slot + 1] = right[i] * gain;
            }
            q->blocks[block % kBlocks] = {position, count};
            q->written.store(at + count, std::memory_order_relaxed);
            q->blocksWritten.store(block + 1, std::memory_order_release);
        }
    }
    inPush_.store(false, std::memory_order_seq_cst);
}

/// One track within a take.
struct StemRecorder::Lane
{
    std::shared_ptr<StemTrack> track;
    std::unique_ptr<StemTrack::Queue> queue = std::make_unique<StemTrack::Queue>();
    std::vector<int> files;   // more than one only to test the load
    int64_t next = 0;         // the position that the files have reached
    int64_t shift = 0;        // added to the track's clock after that went back
    uint64_t bytes = 0;       // of samples, in each file
};

struct StemRecorder::Take
{
    ~Take()
    {
        for (auto &lane : lanes)
            for (int fd : lane->files)
                close(fd);
    }
    std::vector<std::unique_ptr<Lane>> lanes;
    std::optional<int64_t> start;            // the position of the files' first sample
    std::optional<Clock::time_point> heard;   // when the first block came
    Clock::time_point saved = Clock::now();
    size_t toSave = 0;                       // the track to save next
    uint32_t rate = 48000;
    int copies = 1;
    size_t founders = 0;                     // the tracks at its beginning
    StemStatus result = StemStatus::Saved;
    Figures figures;
    std::vector<uint8_t> buffer;
};

StemRecorder::StemRecorder(Options options) : options_(std::move(options))
{
    thread_ = std::thread([this] { run(); });
}

StemRecorder::~StemRecorder()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

std::shared_ptr<StemTrack> StemRecorder::add(const char *name)
{
    auto track = std::make_shared<StemTrack>(name);
    std::lock_guard<std::mutex> lock(mutex_);
    tracks_.push_back(track);
    return track;
}

void StemRecorder::remove(const std::shared_ptr<StemTrack> &track)
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::erase(tracks_, track);
}

std::unique_ptr<StemRecorder::Take> StemRecorder::begin()
{
    auto take = std::make_unique<Take>();
    take->rate = static_cast<uint32_t>(std::lround(rate_.load(std::memory_order_relaxed)));
    take->copies = std::max(1, copies_.load(std::memory_order_relaxed));
    seconds_.store(0, std::memory_order_relaxed);
    error_.store(0, std::memory_order_relaxed);
    if (options_.folder.empty()) {
        take->result = StemStatus::NoCard;
        return take;
    }
    char stamp[64];
    const time_t now = time(nullptr);
    tm local{};
    localtime_r(&now, &local);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", &local);
    if (const double tempo = tempo_.load(std::memory_order_relaxed); tempo > 0.0) {
        const size_t used = strlen(stamp);
        snprintf(stamp + used, sizeof(stamp) - used, " %g BPM", std::round(tempo * 10.0) / 10.0);
    }
    std::error_code error;
    std::filesystem::create_directories(options_.folder, error);
    // The device's clock may be wrong or go back: never write into an older take.
    std::string folder = options_.folder + "/" + stamp;
    for (int i = 2; !error && !std::filesystem::create_directory(folder, error) && !error && i < 1000; ++i)
        folder = options_.folder + "/" + stamp + " " + std::to_string(i);
    if (error) {
        take->result = StemStatus::CannotWrite;
        take->figures.error = error.value();
        return take;
    }
    take->figures.folder = folder;
    return take;
}

/// Opens the queues of tracks that the take doesn't have yet.
void StemRecorder::join(Take &take)
{
    std::vector<std::shared_ptr<StemTrack>> tracks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tracks = tracks_;
    }
    for (auto &track : tracks) {
        if (std::any_of(take.lanes.begin(), take.lanes.end(), [&](const auto &lane) { return lane->track == track; }))
            continue;
        auto lane = std::make_unique<Lane>();
        lane->track = track;
        take.lanes.push_back(std::move(lane));
        track->queue_.store(take.lanes.back()->queue.get(), std::memory_order_seq_cst);
    }
}

/// Whether all tracks that began the take are gone.
bool StemRecorder::orphaned(const Take &take)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return std::none_of(take.lanes.begin(), take.lanes.begin() + static_cast<std::ptrdiff_t>(take.founders),
        [&](const auto &lane) { return std::find(tracks_.begin(), tracks_.end(), lane->track) != tracks_.end(); });
}

bool StemRecorder::openFiles(Take &take, Lane &lane)
{
    char number[16];
    snprintf(number, sizeof(number), "%02d ", take.figures.files / take.copies + 1);
    for (int copy = 1; copy <= take.copies; ++copy) {
        const std::string path = take.figures.folder + "/" + number + fileName(lane.track->name_.load(std::memory_order_relaxed))
                                 + (copy > 1 ? " copy " + std::to_string(copy) : std::string()) + ".wav";
        const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (fd < 0)
            return false;
        lane.files.push_back(fd);
        ++take.figures.files;
        uint8_t header[kHeaderBytes];
        wavHeader(header, 0, take.rate);
        if (!writeAll(fd, header, sizeof(header), 0))
            return false;
    }
    lane.next = *take.start;
    return true;
}

bool StemRecorder::put(Take &take, Lane &lane, const uint8_t *bytes, size_t size)
{
    for (int fd : lane.files) {
        const auto begin = Clock::now();
        if (!writeAll(fd, bytes, size, static_cast<off_t>(kHeaderBytes + lane.bytes)))
            return false;
        take.figures.worstWriteMs = std::max(take.figures.worstWriteMs, msSince(begin));
        take.figures.bytes += size;
    }
    lane.bytes += size;
    lane.next += static_cast<int64_t>(size / kFrameBytes);
    return true;
}

bool StemRecorder::silence(Take &take, Lane &lane, int64_t until)
{
    static constexpr int64_t kPiece = 16384;
    static const uint8_t zeros[kPiece * kFrameBytes] = {};
    const auto most = static_cast<int64_t>((options_.longestFile - lane.bytes) / kFrameBytes);
    until = std::min(until, lane.next + most);
    while (lane.next < until)
        if (!put(take, lane, zeros, static_cast<size_t>(std::min(until - lane.next, kPiece)) * kFrameBytes))
            return false;
    return true;
}

/// Writes what is in the queue. Every block goes to its own position, so a gap becomes silence and
/// the files stay lined up.
bool StemRecorder::drain(Take &take, Lane &lane)
{
    auto &q = *lane.queue;
    const uint32_t end = q.blocksWritten.load(std::memory_order_acquire);
    uint32_t block = q.blocksRead.load(std::memory_order_relaxed);
    uint64_t at = q.read.load(std::memory_order_relaxed);
    if (block == end)
        return true;
    if (lane.files.empty() && !openFiles(take, lane))
        return false;
    take.figures.fullestQueue = std::max(take.figures.fullestQueue,
        static_cast<double>(q.written.load(std::memory_order_relaxed) - at) / StemTrack::kFrames);

    auto &buffer = take.buffer;
    buffer.clear();
    const auto flush = [&] {
        const bool ok = buffer.empty() || put(take, lane, buffer.data(), buffer.size());
        buffer.clear();
        return ok;
    };
    for (; block != end; ++block) {
        const auto [position, frames] = q.blocks[block % StemTrack::kBlocks];
        const auto reached = [&] { return lane.next + static_cast<int64_t>(buffer.size() / kFrameBytes); };
        int64_t place = position + lane.shift;
        // The first blocks may be from before the start. Later, a clock that goes back was reset: go on
        // from here. All tracks see the same reset at the same place.
        if (lane.bytes + buffer.size() > 0 && place + static_cast<int64_t>(frames) <= reached()) {
            lane.shift = reached() - position;
            place = reached();
        }
        if (place > reached() && (!flush() || !silence(take, lane, place)))
            return false;
        const int64_t skip = std::clamp<int64_t>(reached() - place, 0, frames);
        for (uint32_t i = static_cast<uint32_t>(skip); i < frames; ++i) {
            const float *sample = &q.samples[static_cast<size_t>((at + i) % StemTrack::kFrames) * 2];
            const size_t size = buffer.size();
            buffer.resize(size + kFrameBytes);
            put24(&buffer[size], sample[0]);
            put24(&buffer[size + 3], sample[1]);
        }
        at += frames;
        if (buffer.size() >= (1u << 18) && !flush())
            return false;
        q.read.store(at, std::memory_order_release);
        q.blocksRead.store(block + 1, std::memory_order_release);
    }
    return flush();
}

/// Makes a track's files complete as they are now, so that a power cut costs only what comes after.
bool StemRecorder::save(Take &take, Lane &lane)
{
    for (int fd : lane.files) {
        uint8_t header[kHeaderBytes];
        wavHeader(header, static_cast<uint32_t>(lane.bytes), take.rate);
        const auto begin = Clock::now();
        if (!writeAll(fd, header, sizeof(header), 0) || fdatasync(fd) != 0)
            return false;
        take.figures.worstSyncMs = std::max(take.figures.worstSyncMs, msSince(begin));
    }
    take.saved = Clock::now();
    return true;
}

bool StemRecorder::write(Take &take, bool last)
{
    if (!take.start) {
        // The files begin where every track that plays has its first block. One that comes later
        // begins with silence.
        size_t ready = 0;
        int64_t start = INT64_MIN;
        for (auto &lane : take.lanes)
            if (lane->queue->blocksWritten.load(std::memory_order_acquire) > 0) {
                ++ready;
                start = std::max(start, lane->queue->blocks[0].position);
            }
        if (ready == 0)
            return true;
        if (!take.heard)
            take.heard = Clock::now();
        if (!last && ready < take.lanes.size() && Clock::now() - *take.heard < kGather)
            return true;
        take.start = start;
    }
    for (auto &lane : take.lanes)
        if (!drain(take, *lane))
            return false;
    uint64_t longest = 0;
    for (auto &lane : take.lanes)
        longest = std::max(longest, lane->bytes);
    take.figures.seconds = static_cast<double>(longest / kFrameBytes) / take.rate;
    seconds_.store(static_cast<int>(take.figures.seconds), std::memory_order_relaxed);
    // One track at a time: a slow card must not keep the others waiting for all of them.
    if (last || Clock::now() - take.saved < kSaveEvery / take.lanes.size())
        return true;
    struct statvfs space{};
    if (statvfs(take.figures.folder.c_str(), &space) == 0
        && static_cast<uint64_t>(space.f_bavail) * space.f_frsize < options_.keepFree)
        take.result = StemStatus::CardFull;
    // Room for what comes until the next look
    if (longest + uint64_t{take.rate} * kFrameBytes * 20 > options_.longestFile)
        take.result = StemStatus::CardFull;
    return save(take, *take.lanes[take.toSave++ % take.lanes.size()]);
}

void StemRecorder::finish(Take &take)
{
    for (auto &lane : take.lanes) {
        lane->track->queue_.store(nullptr, std::memory_order_seq_cst);
        while (lane->track->inPush_.load(std::memory_order_seq_cst))
            std::this_thread::sleep_for(1ms);
    }
    if (take.result == StemStatus::Saved || take.result == StemStatus::CardFull) {
        errno = 0;
        bool ok = write(take, true);
        int64_t end = INT64_MIN;
        for (auto &lane : take.lanes)
            if (!lane->files.empty())
                end = std::max(end, lane->next);
        for (auto &lane : take.lanes)
            ok = ok && (lane->files.empty() || silence(take, *lane, end)) && save(take, *lane);
        if (!ok) {
            take.figures.error = errno;
            take.result = errno == ENOSPC ? StemStatus::CardFull : StemStatus::CannotWrite;
        }
    }
    if (take.figures.files == 0 && !take.figures.folder.empty())
        rmdir(take.figures.folder.c_str());
    for (auto &lane : take.lanes)
        take.figures.dropped += lane->queue->dropped.load();
    error_.store(take.figures.error, std::memory_order_relaxed);
    if (options_.finished)
        options_.finished(take.figures);
}

void StemRecorder::run()
{
    // Threads inherit the scheduling of their creator, which in Maschine may be real-time.
    sched_param param{};
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &param);
#ifdef __linux__
    pthread_setname_np(pthread_self(), "nightjar-stems");
#endif
    std::unique_ptr<Take> take;
    std::unique_lock<std::mutex> lock(mutex_);
    while (!quit_) {
        lock.unlock();
        const bool wanted = wanted_.load(std::memory_order_relaxed);
        if (wanted && !take) {
            take = begin();
            if (take->result == StemStatus::Saved) {
                join(*take);
                take->founders = take->lanes.size();
                status_.store(StemStatus::Recording, std::memory_order_release);
            }
        }
        if (take) {
            if (take->result == StemStatus::Saved) {
                join(*take);
                if (!write(*take, false)) {
                    take->figures.error = errno;
                    take->result = errno == ENOSPC ? StemStatus::CardFull : StemStatus::CannotWrite;
                }
            }
            // Without its first tracks it belongs to a project that was closed.
            if (!wanted || take->result != StemStatus::Saved || (take->founders > 0 && orphaned(*take))) {
                wanted_.store(false, std::memory_order_relaxed);   // also when it ends by itself
                status_.store(StemStatus::Saving, std::memory_order_relaxed);
                finish(*take);
                const StemStatus result = take->result;
                take.reset();   // closes the files first: the card can go now
                status_.store(result, std::memory_order_release);
            }
        }
        lock.lock();
        wake_.wait_for(lock, take ? kPause : 50ms, [this] { return quit_; });
    }
    lock.unlock();
    if (take)
        finish(*take);
}

} // namespace linksend
