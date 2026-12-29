// Linker maps in the three forms there are, and lists of functions. The texts are made up: the names of the C library, at addresses of nobody.
#include "nue_legacy/dol/loader/executables.hpp"
#include "nue_test.h"

#include <string>
#include <string_view>

using namespace nue::legacy::dol;

namespace {

const Symbol* find(const std::vector<Symbol>& all, const char* name) {
    for (const Symbol& s : all) if (s.name == name) return &s;
    return nullptr;
}
bool is(const std::vector<Symbol>& all, const char* name, uint32_t address, uint32_t size, bool function, const char* section, const char* object) {
    const Symbol* const s = find(all, name);
    if (s && s->address == address && s->size == size && s->function == function && s->section == section && s->object == object) return true;
    if (!s) std::printf("  there is no %s\n", name);
    else std::printf("  %s: %08X, %X bytes, %s, section %s, object %s\n", name, s->address, s->size, s->function ? "function" : "data", s->section.c_str(), s->object.c_str());
    return false;
}

// CodeWarrior for GameCube, later versions: who needs whom, tables with a column for the file, what was left out, and what the linker made.
constexpr const char* kLong =
    "Link map of __start\r\n"
    " 1] __start (func,weak) found in crt.o \r\n"
    "  2] __init_registers (func,local) found in crt.o \r\n"
    "   3] _stack_addr found as linker generated symbol\r\n"
    "  2] memcpy (func,global) found in runtime.a mem.o \r\n"
    "\r\n\r\n"
    ".init section layout\r\n"
    "  Starting        Virtual  File\r\n"
    "  address  Size   address  offset\r\n"
    "  ---------------------------------\r\n"
    "  00000000 0001a8 80003100 00000100  1 .init \tcrt.o \r\n"
    "  00000000 000134 80003100 00000100  4 __start \tcrt.o \r\n"
    "  00000134 000074 80003234 00000234  4 __init_registers \tcrt.o \r\n"
    "\r\n\r\n"
    ".text section layout\r\n"
    "  Starting        Virtual  File\r\n"
    "  address  Size   address  offset\r\n"
    "  ---------------------------------\r\n"
    "  00000000 000050 800034e0 000002c0  1 .text \truntime.a mem.o\r\n"
    "  00000000 000050 800034e0 000002c0  4 memcpy \truntime.a mem.o\r\n"
    "  00000010 000000 800034f0 000002d0    copy_backwards (entry of memcpy) \truntime.a mem.o\r\n"
    "  UNUSED   000024 ........ ........    memccpy runtime.a mem.o\r\n"
    "  00000050 000010 80003530 00000310  1 .text \truntime.a str.o\r\n"
    "  00000050 000000 80003530 00000310    ...text.0 \truntime.a str.o\r\n"
    "  00000050 00000c 80003530 00000310  4 compare<i>__3strFRCi \truntime.a str.o\r\n"
    "  0000005c 000004 8000353c 0000031c  4 *fill* \r\n"
    "  00000060 000008 80003540 00000320  4 deadbeef \truntime.a str.o\r\n"
    "\r\n\r\n"
    ".data section layout\r\n"
    "  Starting        Virtual  File\r\n"
    "  address  Size   address  offset\r\n"
    "  ---------------------------------\r\n"
    "  00000000 000040 80006000 00002e00  8 table \truntime.a mem.o\r\n"
    "  00000040 000004 80006040 00002e40  4 _end_of_data \tLinker Generated Symbol File\r\n"
    "  00000044 00ZZ04 80006044 00002e44  4 damaged \truntime.a mem.o\r\n"
    "\r\n\r\n"
    "Memory map:\r\n"
    "                   Starting Size     File\r\n"
    "                   address           Offset\r\n"
    "             .init  80003100 000001a8 00000100\r\n"
    "\r\n\r\n"
    "Linker generated symbols:\r\n"
    "                    _SDA_BASE_ 80012340\r\n"
    "                   _SDA2_BASE_ 80023450\r\n"
    "                  _stack_addr 00000000\r\n";

TEST_CASE(long_map) {
    std::vector<Symbol> all = {{1, 2, "from before", "", true, ""}};
    std::string error = "none";
    MapReport report;
    CHECK(parse_map(kLong, all, &error, &report));
    CHECK_STR(error.c_str(), "none");
    CHECK_EQ(report.tables, 3u);
    CHECK_EQ(report.not_understood, 1u);
    CHECK_STR(report.first.c_str(), "line 38: 00000044 00ZZ04 80006044 00002e44  4 damaged \truntime.a mem.o");
    CHECK_EQ(all.size(), size_t(10));
    CHECK(is(all, "__start", 0x80003100, 0x134, true, ".init", "crt.o"));
    CHECK(is(all, "__init_registers", 0x80003234, 0x74, true, ".init", "crt.o"));
    CHECK(is(all, "memcpy", 0x800034E0, 0x50, true, ".text", "runtime.a mem.o"));
    CHECK(is(all, "copy_backwards", 0x800034F0, 0, true, ".text", "runtime.a mem.o"));
    CHECK(is(all, "...text.0", 0x80003530, 0, false, ".text", "runtime.a str.o"));
    CHECK(is(all, "compare<i>__3strFRCi", 0x80003530, 0xC, true, ".text", "runtime.a str.o"));
    CHECK(is(all, "deadbeef", 0x80003540, 8, true, ".text", "runtime.a str.o"));       // eight digits of a number, and a name
    CHECK(is(all, "table", 0x80006000, 0x40, false, ".data", "runtime.a mem.o"));
    CHECK(is(all, "_SDA_BASE_", 0x80012340, 0, false, "", ""));
    CHECK(is(all, "_SDA2_BASE_", 0x80023450, 0, false, "", ""));
}

// Earlier versions have no column for the file, and some have no alignment.
TEST_CASE(short_map) {
    const char* const text =
        ".text section layout\n"
        "  Starting        Virtual\n"
        "  address  Size   address\n"
        "  -----------------------\n"
        "  00000000 000020 00000000  1 .text \tmodule.o \n"
        "  00000000 000018 00000000  4 _prolog \tmodule.o \n"
        "  00000018 000004 00000018  4 helper \tmodule.o \n"
        "  0000001c 000004 0000001c  _epilog module.o other\n"
        "  UNUSED   000008 ........  gone module.o\n";
    std::vector<Symbol> all;
    MapReport report;
    CHECK(parse_map(text, all, nullptr, &report));
    CHECK(report.not_understood == 0 && report.first.empty() && report.tables == 1);
    CHECK_EQ(all.size(), size_t(3));
    CHECK(is(all, "_prolog", 0, 0x18, true, ".text", "module.o"));
    CHECK(is(all, "helper", 0x18, 4, true, ".text", "module.o"));
    CHECK(is(all, "_epilog", 0x1C, 4, true, ".text", "module.o other"));           // without a tab
}

// As an emulator writes what it found: virtual addresses in the first column too, long sizes, an alignment of 0, no objects.
TEST_CASE(exported_map) {
    const char* const text =
        ".text section layout\n"
        "  Starting        Virtual\n"
        "  address  Size   address\n"
        "  -----------------------\n"
        "80003100 00000134 80003100 0 __start\n"
        "80003234 00000074 80003234 0 zz_80003234_\n"
        "\n"
        ".data section layout\n"
        "80006000 00000040 80006000 0 table\n";
    std::vector<Symbol> all;
    CHECK(parse_map(text, all, nullptr));
    CHECK_EQ(all.size(), size_t(3));
    CHECK(is(all, "__start", 0x80003100, 0x134, true, ".text", ""));
    CHECK(is(all, "zz_80003234_", 0x80003234, 0x74, true, ".text", ""));
    CHECK(is(all, "table", 0x80006000, 0x40, false, ".data", ""));
}

TEST_CASE(no_map) {
    std::vector<Symbol> all;
    std::string error;
    CHECK(!parse_map("", all, &error) && error.starts_with("map: no table"));
    CHECK(!parse_map("80003100 134 __start\n", all, &error) && error.starts_with("map: no table"));
    CHECK(!parse_map(".text section layout\n  Starting        Virtual\n", all, &error) && error.starts_with("map: 1 tables, and no symbol"));
    MapReport report;
    CHECK(!parse_map("what\nis this\n", all, nullptr, &report));
    CHECK_EQ(report.not_understood, 2u);
    CHECK_STR(report.first.c_str(), "line 1: what");
    // Lines that end anywhere are skipped, not half read.
    const std::string_view line = "  00000000 000134 80003100 00000100  4 __start";
    for (size_t n = 0; n + 7 < line.size(); ++n) {
        std::string text = ".text section layout\n";
        text += line.substr(0, n);
        if (parse_map(text, all, nullptr)) std::printf("  taken: %s\n", text.c_str());
        CHECK(!parse_map(text, all, nullptr));
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(long_map);
RUN(short_map);
RUN(exported_map);
RUN(no_map);
TEST_MAIN_END
