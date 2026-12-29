// The program for nue_sh_recomp from bytes in hand: the boot file, files that are loaded later, what is refused; and programs in memory.
#include "loader_disc.hpp"

#include "nue_legacy/dreamcast/loader/program.hpp"

using namespace loader_test;
namespace sh = nue::legacy::sh;

TEST_CASE(boot_file_as_a_program) {
    const Bytes boot = noise(5000, 1);
    const sh::Program p = dreamcast::make_program("game", "1ST_READ.BIN", boot);
    CHECK(p.profile == sh::Profile::sh4);
    CHECK_STR(p.name.c_str(), "game");
    CHECK_EQ(p.entry, 0x8C010000u);
    CHECK_EQ(p.sections.size(), size_t(1));
    CHECK_STR(p.sections[0].name.c_str(), "1ST_READ.BIN");
    CHECK_EQ(p.sections[0].address, 0x8C010000u);
    CHECK(p.sections[0].code && p.sections[0].resident && p.sections[0].bytes == boot);
    // The file that the tool writes.
    const Bytes saved = p.save();
    sh::Program again;
    std::string error;
    CHECK(sh::Program::load(saved.data(), saved.size(), &again, &error));
    CHECK(again.entry == p.entry && again.sections.size() == 1 && again.sections[0].bytes == boot && again.sections[0].resident);
}

TEST_CASE(files_that_are_loaded_later) {
    sh::Program p = dreamcast::make_program("game", "1ST_READ.BIN", noise(5000, 1));
    const Bytes stage = noise(3000, 2);
    std::string error;
    dreamcast::ProgramFile f;
    f.name = "DATA/STAGE1.BIN";
    f.address = 0x0C400000;                                        // the same memory in another view
    CHECK(dreamcast::add_file(&p, f, stage, &error));
    f.name = "DATA\\STAGE2.BIN";
    f.address = 0xAC400000;                                        // two programs that take each other's place
    f.offset = 0x100;
    f.size = 0x200;
    CHECK(dreamcast::add_file(&p, f, stage, &error));
    f = {};
    f.name = "TABLE.DAT";
    f.address = 0x8C500001;
    f.section = "table";
    f.code = false;
    f.resident = true;
    CHECK(dreamcast::add_file(&p, f, stage, &error));
    CHECK_EQ(p.sections.size(), size_t(4));
    if (p.sections.size() != 4) return;
    CHECK_STR(p.sections[1].name.c_str(), "STAGE1.BIN");
    CHECK_EQ(p.sections[1].address, 0x8C400000u);
    CHECK(p.sections[1].bytes == stage && p.sections[1].code && !p.sections[1].resident);
    CHECK_STR(p.sections[2].name.c_str(), "STAGE2.BIN");
    CHECK_EQ(p.sections[2].address, 0x8C400000u);
    CHECK(p.sections[2].bytes == Bytes(stage.begin() + 0x100, stage.begin() + 0x300));
    CHECK_STR(p.sections[3].name.c_str(), "table");
    CHECK(!p.sections[3].code && p.sections[3].resident);

    Bytes memory(16 << 20, 0x55);
    CHECK(dreamcast::load(p, memory.data(), &error));
    CHECK(std::equal(p.sections[0].bytes.begin(), p.sections[0].bytes.end(), memory.begin() + 0x10000));
    CHECK(std::equal(stage.begin(), stage.end(), memory.begin() + 0x500001));
    CHECK(memory[0x400000] == 0x55 && memory[0x10000 - 1] == 0x55 && memory[0x10000 + 5000] == 0x55);       // what comes later is not there yet
}

TEST_CASE(what_is_refused) {
    sh::Program p = dreamcast::make_program("game", "1ST_READ.BIN", noise(5000, 1));
    const Bytes stage = noise(3000, 2);
    const auto refused = [&](uint32_t address, uint32_t offset, uint32_t size, const std::string& section, bool resident, const char* why) {
        dreamcast::ProgramFile f;
        f.name = "STAGE1.BIN";
        f.address = address;
        f.offset = offset;
        f.size = size;
        f.section = section;
        f.resident = resident;
        std::string error;
        CHECK(!dreamcast::add_file(&p, f, stage, &error));
        CHECK(contains(error, "STAGE1.BIN"));
        CHECK(contains(error, why));
        CHECK_EQ(p.sections.size(), size_t(1));
    };
    for (const uint32_t address : {0u, 0x8C00u, 0x00400000u, 0xA05F8000u, 0xCC400000u, 0xEC400000u, 0x84000000u}) refused(address, 0, 0, "", false, "not an address of main memory");
    refused(0x8C400001, 0, 0, "", false, "odd");
    refused(0x8C400000, 3000, 0, "", false, "3000 bytes");
    refused(0x8C400000, 1, 3000, "", false, "3000 bytes");
    refused(0x8C400000, UINT32_MAX, UINT32_MAX, "", false, "3000 bytes");
    refused(0x8CFFFFF0, 0, 0, "", false, "does not fit");
    refused(0x8C400000, 0, 0, "1ST_READ.BIN", false, "another name");
    refused(0x8C010800, 0, 0, "", true, "1ST_READ.BIN");
}

TEST_CASE(programs_that_cannot_be_loaded) {
    Bytes memory(16 << 20, 0x55);
    const Bytes before = memory;
    std::string error;
    sh::Program p = dreamcast::make_program("game", "1ST_READ.BIN", noise(5000, 1));
    p.sections[0].resident = false;
    CHECK(!dreamcast::load(p, memory.data(), &error) && contains(error, "no section"));
    p.sections[0].resident = true;
    p.sections[0].address = 0x8CFFFF00;
    CHECK(!dreamcast::load(p, memory.data(), &error) && contains(error, "1ST_READ.BIN"));
    p.sections[0].address = 0x06004000;
    CHECK(!dreamcast::load(p, memory.data(), &error) && contains(error, "1ST_READ.BIN"));
    p = {};
    CHECK(!dreamcast::load(p, memory.data(), &error) && contains(error, "processor"));
    CHECK(memory == before);
}

TEST_MAIN_BEGIN
    RUN(boot_file_as_a_program);
    RUN(files_that_are_loaded_later);
    RUN(what_is_refused);
    RUN(programs_that_cannot_be_loaded);
TEST_MAIN_END
