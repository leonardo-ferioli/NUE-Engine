// Executables with several faults at once: parse() answers, and what it takes is loaded, unpacked and unloaded without a byte written outside the image.
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstring>
#include <iterator>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

namespace {
constexpr uint32_t kBegin = 0x10000, kArena = 0x40000;

std::vector<uint8_t> whole() {                                                      // with everything a header can name
    XbeBuilder x;
    x.header_size = 0x184;
    x.section(".text", 0x11000, std::vector<uint8_t>(0x40, 0xC3), kCode, 0x100);
    std::vector<uint8_t> data(0x100);
    const auto put = [&](size_t at, uint32_t v) { std::memcpy(&data[at], &v, 4); };
    put(0, 0x80000008); put(4, 0x8000009C); put(8, 0x80000031);
    put(0x20, 0x12040); put(0x24, 0x12050); put(0x28, 0x12060); put(0x2C, 0x12070); put(0x30, 16);
    put(0x70, 0x11010);
    x.section(".data", 0x12000, data, kData, 0x900);
    x.section("LATE", 0x12900, std::vector<uint8_t>(0x80, 0x22), kExecutable, 0x100);
    x.section("$$XTIMAGE", 0x12A00, std::vector<uint8_t>(0x40, 0x33), 8);
    x.entry = 0x11000;
    x.imports = 0x12000;
    x.tls = 0x12020;
    x.libraries = {{"XAPILIB", 1, 0, 5849, 1}, {"LIBC", 1, 0, 5849, 1}};
    x.features = {{"XBOXLIVE", 1, 0, 5849, 1}};
    x.debug_path = "d:\\a\\b.exe";
    x.debug_file_unicode = u"b.exe";
    return x.build();
}

struct Answer { bool parsed = false, loaded = false, clean = true; };
Answer try_it(std::span<const uint8_t> file) {
    static std::vector<uint8_t> memory(kArena);
    std::fill(memory.begin(), memory.end(), uint8_t(0xEE));
    Answer a;
    Xbe x;
    std::string error;
    a.parsed = parse(file, x, &error);
    if (a.parsed != error.empty()) a.clean = false;
    if (a.parsed) {
        const nue::legacy::x86::Program p = to_program(file, x, "t");
        a.clean = a.clean && p.imports.size() == x.imports.size() && inserted_file(file, x).size() <= file.size();
    }
    uint32_t end = kBegin;
    const Target target{memory.data(), [&](uint32_t address, uint32_t bytes) {
        if (address != kBegin || bytes > kArena - 0x1000 - kBegin) return false;    // a page is left behind it to look at
        end = address + bytes;
        std::memset(&memory[address], 0, bytes);
        return true;
    }, [](uint32_t ordinal) { return ordinal; }};
    Image image;
    a.loaded = Image::load(file, target, image);
    if (a.loaded && !a.parsed) a.clean = false;
    if (a.loaded) {
        for (const XbeSection& s : image.xbe().sections) { image.load_section(s.header); image.load_section(s.header); }
        for (const XbeSection& s : image.xbe().sections) for (unsigned n = 0; n < 4; ++n) image.unload_section(s.header);
        image.code_hash();
    }
    const auto untouched = [](uint8_t b) { return b == 0xEE; };
    a.clean = a.clean && std::all_of(memory.begin(), memory.begin() + kBegin, untouched) && std::all_of(memory.begin() + end, memory.end(), untouched);
    return a;
}
}  // namespace

TEST_CASE(nothing_damaged) {
    const std::vector<uint8_t> file = whole();
    const Answer a = try_it(file);
    CHECK(a.parsed && a.loaded && a.clean);
    Xbe x;
    CHECK(parse(file, x) && x.tls.callbacks.size() == 1 && x.features.size() == 1 && x.libraries.size() == 2 && x.imports.size() == 3 && x.debug_file == "b.exe" && !inserted_file(file, x).empty());
}

TEST_CASE(cut_anywhere) {
    const std::vector<uint8_t> file = whole();
    unsigned parsed = 0, dirty = 0;
    for (size_t length = 0; length < file.size(); length += length < 0x800 ? 1 : 61) {
        const Answer a = try_it({file.data(), length});
        parsed += a.parsed;
        dirty += !a.clean;
    }
    CHECK_EQ(parsed, 0u);                                                           // the last section's bytes end the file
    CHECK_EQ(dirty, 0u);
}

TEST_CASE(faults_together) {
    const std::vector<uint8_t> good = whole();
    const uint32_t words[] = {0, 1, 4, 0xFF, 0x1000, 0x10000, 0x10001, 0x10FFC, 0x10FFF, 0x11000, 0x12000, 0x12004, 0x12FFF, 0x13000, 0x20000, 0x7FFDFFFF, 0x7FFFFFFF, 0x80000000, 0x80000031, 0xFFFFFFFC, 0xFFFFFFFF};
    uint32_t random = 1;
    const auto next = [&](uint32_t below) { random = random * 1664525 + 1013904223; return (random >> 8) % below; };
    unsigned loaded = 0, refused = 0, dirty = 0;
    for (unsigned n = 0; n < 6000; ++n) {
        std::vector<uint8_t> file = good;
        for (uint32_t faults = 1 + next(3); faults; --faults) {
            const size_t at = next(4) == 0 ? 0x2000 + 4 * next(0x40) : 0x104 + 4 * next(0x180);     // the words of .data, or those of the headers
            const uint32_t v = next(3) == 0 ? next(0x7FFFFF) : words[next(uint32_t(std::size(words)))];
            std::memcpy(&file[at], &v, 4);
        }
        const Answer a = try_it(file);
        ++(a.loaded ? loaded : refused);
        dirty += !a.clean;
    }
    CHECK_EQ(dirty, 0u);
    CHECK(loaded > 300 && refused > 300);                                           // both ways were walked
}

TEST_MAIN_BEGIN
    RUN(nothing_damaged);
    RUN(cut_anywhere);
    RUN(faults_together);
TEST_MAIN_END
