// Sections on demand. The linker packs them, so neighbours share pages: what one brings and takes away must leave the other alone.
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_test.h"

#include <cstring>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

namespace {
// ONE is in a page with the end of .rdata; ONE, TWO and THREE share the next; THREE has a page of its own as well.
constexpr uint32_t kOne = 0x12F00, kTwo = 0x13040, kThree = 0x13100;
struct Running {
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x20000, 0xEE), file;
    Image image;

    explicit Running(bool counts_are_zero = true) {
        XbeBuilder x;
        x.section(".text", 0x11000, {0xC3}, kCode, 0x100);
        std::vector<uint8_t> data(0xF00, 0x11);
        const uint32_t table[2] = {0x80000031, 0};
        std::memcpy(data.data(), table, 8);
        x.section(".rdata", 0x12000, data, kPreload);
        x.section("ONE", kOne, std::vector<uint8_t>(0x120, 0x22), kWritable, 0x140);        // the last 0x20 bytes are not in the file
        x.section("TWO", kTwo, std::vector<uint8_t>(0xC0, 0x33), kWritable);
        x.section("THREE", kThree, std::vector<uint8_t>(0x1000, 0x44), kWritable, 0x1100);
        x.entry = 0x11000;
        x.imports = 0x12000;
        file = x.build();
        // A file whose counts of references are not zero, as a tool may leave them: the kernel starts to count anew.
        if (!counts_are_zero) for (size_t n = 0; n < 5; ++n) file[x.header_of(n) - XbeBuilder::kBase + 0x18] = 7;
        const Target target{memory.data(), [this](uint32_t address, uint32_t bytes) { std::memset(&memory[address], 0, bytes); return true; }, [](uint32_t ordinal) { return ordinal; }};
        std::string error;
        CHECK(Image::load(file, target, image, &error));
        CHECK_STR(error.c_str(), "");
    }
    const XbeSection& section(size_t n) const { return image.xbe().sections[n]; }
    bool load(size_t n) { return image.load_section(section(n).header) == kStatusSuccess; }
    bool unload(size_t n) { return image.unload_section(section(n).header) == kStatusSuccess; }
    uint32_t references(size_t n) const { uint32_t v; std::memcpy(&v, &memory[section(n).header + 0x18], 4); return v; }
    uint32_t head(size_t n) const { uint16_t v; std::memcpy(&v, &memory[section(n).head_count], 2); return v; }
    uint32_t tail(size_t n) const { uint16_t v; std::memcpy(&v, &memory[section(n).tail_count], 2); return v; }
    bool holds(uint32_t begin, uint32_t end, uint8_t value) const { for (uint32_t a = begin; a < end; ++a) if (memory[a] != value) return false; return true; }
};
enum { kRdata = 1, kFirst = 2, kSecond = 3, kThird = 4 };
}  // namespace

TEST_CASE(a_neighbour_comes_and_goes) {
    Running t;
    CHECK(t.references(kRdata) == 1 && t.references(kFirst) == 0 && t.head(kFirst) == 1 && t.tail(kFirst) == 0);
    CHECK(t.holds(kOne, 0x15000, 0));                                               // nothing of the others yet
    CHECK(t.load(kFirst));
    CHECK(t.holds(0x12008, kOne, 0x11) && t.holds(kOne, kOne + 0x120, 0x22) && t.holds(kOne + 0x120, kOne + 0x140, 0) && t.holds(kTwo, 0x15000, 0));
    CHECK(t.head(kFirst) == 2 && t.tail(kFirst) == 1 && t.head(kSecond) == 1);      // a counter for each boundary

    // The title writes to what it has. The next section comes into the same page and leaves that alone.
    std::memset(&t.memory[kOne], 0x55, 0x140);
    std::memset(&t.memory[0x12EF0], 0x66, 0x10);
    CHECK(t.load(kSecond));
    CHECK(t.holds(0x12EF0, kOne, 0x66) && t.holds(kOne, kTwo, 0x55) && t.holds(kTwo, kTwo + 0xC0, 0x33));
    CHECK(t.head(kSecond) == 2 && t.tail(kSecond) == 1);

    // The first one goes and comes back: new from the file, up to its last byte, with what the second has written still there.
    std::memset(&t.memory[kTwo], 0x77, 0xC0);
    CHECK(t.unload(kFirst));
    CHECK(t.references(kFirst) == 0 && t.head(kSecond) == 1 && t.head(kFirst) == 1);
    CHECK(t.holds(kTwo, kTwo + 0xC0, 0x77));
    CHECK(t.load(kFirst));
    CHECK(t.holds(kOne, kOne + 0x120, 0x22) && t.holds(kOne + 0x120, kTwo, 0) && t.holds(kTwo, kTwo + 0xC0, 0x77) && t.holds(0x12EF0, kOne, 0x66));

    // A section that is there already is not read again, however often it is asked for.
    CHECK(t.load(kSecond) && t.load(kSecond) && t.references(kSecond) == 3 && t.head(kSecond) == 2);
    CHECK(t.holds(kTwo, kTwo + 0xC0, 0x77));
    CHECK(t.unload(kSecond) && t.unload(kSecond) && t.head(kSecond) == 2 && t.unload(kSecond) && t.head(kSecond) == 1 && !t.unload(kSecond));
    CHECK(t.references(kSecond) == 0 && t.head(kSecond) == 1);
}

// Pages come from the kernel zeroed. What is left in one of a section that has gone, and what the title wrote between two, is not there when the page comes anew.
TEST_CASE(new_pages_are_zero) {
    Running t;
    CHECK(t.load(kThird));
    CHECK(t.holds(0x13000, kThree, 0) && t.holds(kThree, 0x14100, 0x44) && t.holds(0x14100, 0x14200, 0));
    std::memset(&t.memory[0x14200], 0x99, 0x100);                                   // behind the section, in its last page
    CHECK(t.unload(kThird));
    CHECK(t.holds(kThree, 0x14100, 0x44));                                          // here it stays, which the console does not promise
    CHECK(t.load(kSecond));                                                         // only it is in the page now
    CHECK(t.holds(0x13000, kTwo, 0) && t.holds(kTwo, kTwo + 0xC0, 0x33) && t.holds(kThree, 0x14000, 0));
    CHECK(t.load(kThird));
    CHECK(t.holds(kTwo, kTwo + 0xC0, 0x33) && t.holds(kThree, 0x14100, 0x44) && t.holds(0x14100, 0x15000, 0));
}

TEST_CASE(counts_in_the_file) {
    Running t(false);
    CHECK(t.references(0) == 1 && t.references(kRdata) == 1 && t.references(kFirst) == 0 && t.references(kThird) == 0);
    CHECK(t.holds(kOne, 0x15000, 0) && t.load(kFirst) && t.holds(kOne, kOne + 0x120, 0x22));
    CHECK(!t.unload(kThird));
    CHECK(t.image.load_section(t.section(kThird).header + 4) == kStatusInvalidParameter && t.image.unload_section(0) == kStatusInvalidParameter);
}

TEST_MAIN_BEGIN
    RUN(a_neighbour_comes_and_goes);
    RUN(new_pages_are_zero);
    RUN(counts_in_the_file);
TEST_MAIN_END
