// A disc and its boot file into the console's memory, and the comparison with what was translated. The boot file is in hand here; test_files.cpp reads it from the disc.
#include "loader_disc.hpp"

#include "nue_legacy/dreamcast/loader/program.hpp"

using namespace loader_test;
namespace sh = nue::legacy::sh;
using dreamcast::BootFile;
using dreamcast::LoadCheck;

static BootFile boot_file(const Bytes& bytes) {
    BootFile f;
    f.name = "1ST_READ.BIN";
    dreamcast::finish_boot_file(bytes, false, dreamcast::BootOrder::by_disc, &f);
    return f;
}

TEST_CASE(into_memory) {
    const Bytes area = boot_area(), program = noise(70001, 9);
    const auto disc = gd_rom(area).open();
    const BootFile file = boot_file(program);
    Bytes memory(16 << 20, 0x55);
    dreamcast::Loaded loaded;
    std::string error;
    LoadCheck check;
    check.hash = file.hash;
    CHECK(dreamcast::load(*disc, file, memory.data(), check, &loaded, &error));
    CHECK(std::equal(area.begin(), area.end(), memory.begin() + 0x8000));
    CHECK(std::equal(program.begin(), program.end(), memory.begin() + 0x10000));
    CHECK(std::all_of(memory.begin(), memory.begin() + 0x8000, [](uint8_t b) { return b == 0x55; }));
    CHECK(std::all_of(memory.begin() + 0x10000 + 70001, memory.end(), [](uint8_t b) { return b == 0x55; }));
    CHECK_EQ(loaded.entry, 0x8C010000u);
    CHECK_EQ(loaded.bytes, 70001u);
    CHECK(loaded.hash == file.hash);
    CHECK_STR(loaded.info.title.c_str(), "A DISC OF THE TESTS");
}

TEST_CASE(another_program) {
    const auto disc = gd_rom(boot_area()).open();
    const Bytes program = noise(5000, 9);
    Bytes memory(16 << 20, 0x55);
    const Bytes before = memory;
    std::string error;
    LoadCheck check;
    check.hash = 0x0123456789ABCDEFull;
    CHECK(!dreamcast::load(*disc, boot_file(program), memory.data(), check, nullptr, &error));
    CHECK(contains(error, "0123456789ABCDEF"));

    // By the code of the translation: only the bytes that it was made from count.
    const sh::CodeRange ranges[] = {{0x20, 0x100}, {0x800, 0x40}};
    sh::CodeSection sections[3] = {};
    sections[0] = {"1ST_READ.BIN", 0x8C010000, 5000, ranges, 2, sh::code_hash(program.data(), 5000, ranges, 2), 0, nullptr, 0, true};
    sections[1] = {"overlay", 0x8C010000, 5000, nullptr, 0, 1, 0, nullptr, 0, false};       // comes later: not compared
    sections[2] = {"elsewhere", 0x8C400000, 64, nullptr, 0, 1, 0, nullptr, 0, true};        // not in the boot file
    sh::CodeModule module = {sh::kCodeModuleVersion, sh::Profile::sh4, "game", 0x8C010000, sections, 3};
    check = {};
    check.module = &module;
    CHECK(dreamcast::load(*disc, boot_file(program), memory.data(), check, nullptr, &error));
    memory = before;
    Bytes changed = program;
    changed[0x10] ^= 1;                                            // data that the translation did not look at
    CHECK(dreamcast::load(*disc, boot_file(changed), memory.data(), check, nullptr, &error));
    memory = before;
    changed[0x810] ^= 1;
    CHECK(!dreamcast::load(*disc, boot_file(changed), memory.data(), check, nullptr, &error));
    CHECK(contains(error, "1ST_READ.BIN"));
    changed = Bytes(program.begin(), program.begin() + 4000);      // shorter than what was translated
    CHECK(!dreamcast::load(*disc, boot_file(changed), memory.data(), check, nullptr, &error));
    CHECK(memory == before);
}

TEST_CASE(what_cannot_be_loaded) {
    Bytes memory(16 << 20, 0x55);
    const Bytes before = memory;
    std::string error;
    const auto disc = gd_rom(boot_area()).open();
    CHECK(!dreamcast::load(*disc, boot_file({}), memory.data(), {}, nullptr, &error) && contains(error, "empty"));
    CHECK(!dreamcast::load(*disc, boot_file(Bytes((16 << 20) - 0x10000 + 1, 9)), memory.data(), {}, nullptr, &error) && contains(error, "longer"));
    const auto none = gd_rom(noise(20 * 2048, 4)).open();
    CHECK(!dreamcast::load(*none, boot_file(noise(100, 1)), memory.data(), {}, nullptr, &error) && contains(error, "description"));
    const auto cut = gd_rom(Bytes(boot_area().size() - 4096, ' ')).open();                  // 14 sectors of a boot area
    CHECK(!dreamcast::load(*cut, boot_file(noise(100, 1)), memory.data(), {}, nullptr, &error) && contains(error, "sector 14"));
    CHECK(memory == before);
    CHECK(dreamcast::load(*disc, boot_file(Bytes((16 << 20) - 0x10000, 9)), memory.data(), {}, nullptr, &error));       // to the last byte
    CHECK(memory.back() == 9);
}

TEST_MAIN_BEGIN
    RUN(into_memory);
    RUN(another_program);
    RUN(what_cannot_be_loaded);
TEST_MAIN_END
