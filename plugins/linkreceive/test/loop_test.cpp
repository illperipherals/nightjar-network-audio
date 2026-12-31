// SPDX-License-Identifier: GPL-2.0-or-later
// The file of a kept loop: whole or not there, and never over another. Drop reads one from here in drop/test/server_test.py.
//   loop_test <folder>     only writes a loop there: 2 bars at 121.5 BPM, whose left samples count up
#include "../LoopFile.h"
#include <fstream>
#include <iterator>
using namespace linkreceive;
namespace fs = std::filesystem;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

static LoopFile loop()
{
    LoopFile f; f.bars = 2; f.tempo = 121.5; f.name = "Bass é"; f.from = "Ana's Mac";
    const int frames = int(8 * 60 / f.tempo * f.rate + .5); for (int i = 0; i < frames; ++i) { f.samples.push_back(int16_t(i % 30000)); f.samples.push_back(-1); }
    return f;
}
int main(int argc, char **argv)
{
    if (argc > 1) return loop().write(argv[1]) != KeepStatus::Saved;
    const fs::path base = fs::temp_directory_path() / ("loop_test " + std::to_string(getpid())), folder = base / "Nightjar Drop/Kept loops"; fs::create_directories(base);
    const auto files = [&] { std::vector<fs::path> all; for (auto &e : fs::directory_iterator(folder)) if (e.path().filename() != "New") all.push_back(e.path()); return all; };
    LoopFile f = loop(); CHECK(f.write("") == KeepStatus::NoCard);
    CHECK(f.write(folder) == KeepStatus::Saved && f.write(folder) == KeepStatus::Saved); CHECK(files().size() == 2 && fs::exists(folder / "New") && fs::file_size(folder / "New") == 0);
    std::ifstream in(files()[0], std::ios::binary); const std::vector<uint8_t> read{std::istreambuf_iterator<char>(in), {}}; CHECK(read == f.bytes());
    CHECK(read.size() % 2 == 0); CHECK(read[4] + (read[5] << 8) + (read[6] << 16) + 8u == read.size());
    fs::remove_all(folder); std::ofstream(folder) << "in the way"; CHECK(f.write(folder) == KeepStatus::CannotWrite); fs::remove_all(base);
    puts(bad ? "loop test FAILED" : "loop test passed"); return bad != 0;
}
