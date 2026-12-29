// PS-X EXE: the header's fields arrive, damaged ones are refused with a message, memory looks as the console's kernel leaves it, and the recompiler gets the same bytes.
#include "nue_legacy/ps1/loader/exe.hpp"
#include "nue_legacy/ps1/ps1.hpp"

#include "loader_support.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::ps1;

TEST_CASE(a_good_header) {
    ExeFields f;
    f.zero_address = 0x80011000;
    f.zero_size = 0x234;
    f.stack_offset = 0x10;
    const std::vector<uint8_t> file = make_exe(f);
    Exe exe;
    std::string error;
    CHECK(parse_exe(file, &exe, &error));
    CHECK_STR(error.c_str(), "");
    CHECK(exe.pc == 0x80010008 && exe.gp == 0x80018000 && exe.address == 0x80010000 && exe.size == 0x800);
    CHECK(exe.zero_address == 0x80011000 && exe.zero_size == 0x234 && exe.stack == 0x801FFFF0 && exe.stack_offset == 0x10);
    CHECK_EQ(exe.image.size(), size_t(0x800));
    CHECK(exe.image.data() == file.data() + 0x800);
    CHECK(parse_exe(file, nullptr, nullptr));                                // only the question
}

TEST_CASE(what_is_not_checked) {
    ExeFields f;
    std::vector<uint8_t> file = make_exe(f);
    file.resize(file.size() + 0x800, 0xEE);                                  // sectors behind the image
    put32(file, 0x20, 0x12345678);                                           // a data section that the kernel does not load
    put32(file, 0x24, 0x7FFFFFFF);
    put32(file, 0x28, 0xDEADBEEF);                                           // the address of a zero range of 0 bytes
    std::memset(file.data() + 0x4C, 0xFF, 0x7B4);                            // the text about the region, and the rest of the header
    Exe exe;
    std::string error;
    CHECK(parse_exe(file, &exe, &error));
    CHECK_EQ(exe.image.size(), size_t(0x800));
}

TEST_CASE(the_whole_memory) {
    ExeFields f;                                                             // up to the last byte, in each view
    for (const uint32_t view : {0x00000000u, 0x80000000u, 0xA0000000u}) {
        f.address = view | 0x1FF800;
        f.pc = view | 0x1FFFFC;
        CHECK(parse_exe(make_exe(f), nullptr, nullptr));
    }
}

static void refused(const std::vector<uint8_t>& file, const char* says) {
    Exe exe;
    exe.pc = 1234;
    std::string error;
    CHECK(!parse_exe(file, &exe, &error));
    if (error.find(says) == std::string::npos) std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), says);
    CHECK(error.find(says) != std::string::npos);
    CHECK_EQ(exe.pc, 1234u);                                                 // nothing was written
}

TEST_CASE(damaged_headers) {
    refused({}, "not a PS-X EXE");
    refused(bytes_of("PS-X EX"), "not a PS-X EXE");
    std::vector<uint8_t> file = make_exe({});
    file[0] = 'Q';
    refused(file, "not a PS-X EXE");
    file = make_exe({});
    file[7] = 'R';
    refused(file, "PS-X EXR");
    file = make_exe({});
    file.resize(0x7FF);
    refused(file, "shorter than its header");
    file = make_exe({});
    file.pop_back();
    refused(file, "only 2047 after the header");
    file = make_exe({});
    file.resize(0x800);
    refused(file, "only 0 after the header");

    const auto with = [](void (*change)(ExeFields&)) { ExeFields f; change(f); std::vector<uint8_t> made = make_exe(ExeFields{}); const std::vector<uint8_t> head = make_exe(f, {0}); std::memcpy(made.data(), head.data(), 0x800); return made; };
    refused(with([](ExeFields& f) { f.size = 0; }), "without an image");
    refused(with([](ExeFields& f) { f.size = 0xFFFFFFFF; }), "has 4294967295 bytes");
    refused(with([](ExeFields& f) { f.address = 0x80010002; }), "not the address of an instruction");
    refused(with([](ExeFields& f) { f.address = f.pc = 0x801FF804; }), "outside the console's 2 MiB");
    refused(with([](ExeFields& f) { f.address = f.pc = 0x80200000; }), "outside the console's 2 MiB");
    refused(with([](ExeFields& f) { f.address = f.pc = 0xC0010000; }), "outside the console's 2 MiB");         // the fourth quarter has no memory
    refused(with([](ExeFields& f) { f.address = f.pc = 0x20010000; }), "outside the console's 2 MiB");
    refused(with([](ExeFields& f) { f.zero_address = 0x801FFF00; f.zero_size = 0x104; }), "clears 260 bytes at 801FFF00");
    refused(with([](ExeFields& f) { f.zero_address = 0x80010000; f.zero_size = 0xFFFFFFF0; }), "clears");
    refused(with([](ExeFields& f) { f.pc = 0x80010800; }), "starts at 80010800");
    refused(with([](ExeFields& f) { f.pc = 0x8000FFFC; }), "starts at 8000FFFC");
    refused(with([](ExeFields& f) { f.pc = 0x80010006; }), "starts at 80010006");
}

TEST_CASE(memory_after_loading) {
    ExeFields f;
    f.zero_address = 0x800107F0;                                             // begins in the padding of the image, as linkers leave it
    f.zero_size = 0x30;
    const std::vector<uint8_t> file = make_exe(f);
    Exe exe;
    CHECK(parse_exe(file, &exe, nullptr));
    std::vector<uint8_t> ram(kRamBytes, 0xCC);
    place_exe(exe, ram.data());
    bool image = true, zeros = true, rest = true;
    for (uint32_t at = 0; at < kRamBytes; ++at) {
        if (at >= 0x107F0 && at < 0x10820) zeros &= ram[at] == 0;
        else if (at >= 0x10000 && at < 0x10800) image &= ram[at] == file[at - 0x10000 + 0x800];
        else rest &= ram[at] == 0xCC;
    }
    CHECK(image);
    CHECK(zeros);
    CHECK(rest);

    // The recompiler sees what is in memory then: the bridge compares the two.
    const mips::Program p = program_from_exe(exe, "game");
    CHECK(p.profile == mips::Profile::r3000a);
    CHECK_STR(p.name.c_str(), "game");
    CHECK(p.entry == f.pc && p.gp == f.gp);
    CHECK_EQ(p.sections.size(), size_t(1));
    const mips::ProgramSection& s = p.sections[0];
    CHECK(s.code && s.writable && !s.relocatable && !s.key && s.address == 0x80010000 && s.size == 0x800);
    CHECK_EQ(s.bytes.size(), size_t(0x800));
    CHECK(!std::memcmp(s.bytes.data(), ram.data() + 0x10000, 0x800));
}

TEST_CASE(the_view_of_the_entry_point) {
    ExeFields f;
    f.address = 0x00010000;                                                  // the header says where in memory, the entry point in which view
    Exe exe;
    const std::vector<uint8_t> file = make_exe(f);
    CHECK(parse_exe(file, &exe, nullptr));
    CHECK_EQ(program_from_exe(exe, "x").sections[0].address, 0x80010000u);
}

TEST_MAIN_BEGIN
RUN(a_good_header);
RUN(what_is_not_checked);
RUN(the_whole_memory);
RUN(damaged_headers);
RUN(memory_after_loading);
RUN(the_view_of_the_entry_point);
TEST_MAIN_END
