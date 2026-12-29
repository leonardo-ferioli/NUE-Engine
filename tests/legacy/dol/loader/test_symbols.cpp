// A port's own list of functions, and the symbols of a project of decomp-toolkit.
#include "nue_legacy/dol/loader/executables.hpp"
#include "nue_test.h"

using namespace nue::legacy::dol;

namespace {

TEST_CASE(plain_list) {
    std::vector<Symbol> all = {{1, 2, "from before", "", true, ""}};
    std::string error = "none";
    CHECK(parse_symbols("# the start\n80003100 120 __start\r\n\n// more\n  0x80003220\t0x40  memcpy  \n80003260 add\n80003270 10 operator new(unsigned long)\n01000040 8 _epilog", all, &error));
    CHECK_STR(error.c_str(), "none");
    CHECK_EQ(all.size(), size_t(5));
    if (all.size() != 5) return;
    CHECK(all[0].address == 0x80003100 && all[0].size == 0x120 && all[0].name == "__start" && all[0].function && all[0].section.empty());
    CHECK(all[1].address == 0x80003220 && all[1].size == 0x40 && all[1].name == "memcpy");
    CHECK(all[2].address == 0x80003260 && all[2].size == 0 && all[2].name == "add");       // which is a number, too
    CHECK(all[3].size == 0x10 && all[3].name == "operator new(unsigned long)");
    CHECK(all[4].address == 0x01000040 && all[4].size == 8);
}

TEST_CASE(toolkit_list) {
    std::vector<Symbol> all;
    CHECK(parse_symbols("__start = .init:0x80003100; // type:function size:0x120 scope:global\n"
                        "lbl_80006000 = .data:0x80006000; // type:object size:0x40 scope:local data:4byte\n"
                        "@stringBase0 = .rodata:0x00000010; // type:object size:0x8\n"
                        "_epilog = .text:0x00000040; // scope:global type:function\n"
                        "_SDA_BASE_ = 0x80012340;\n", all, nullptr));
    CHECK_EQ(all.size(), size_t(5));
    if (all.size() != 5) return;
    CHECK(all[0].name == "__start" && all[0].section == ".init" && all[0].address == 0x80003100 && all[0].size == 0x120 && all[0].function);
    CHECK(all[1].name == "lbl_80006000" && all[1].section == ".data" && all[1].size == 0x40 && !all[1].function);
    CHECK(all[2].name == "@stringBase0" && all[2].address == 0x10);
    CHECK(all[3].section == ".text" && all[3].size == 0 && all[3].function);
    CHECK(all[4].name == "_SDA_BASE_" && all[4].section.empty() && all[4].address == 0x80012340 && !all[4].function);
}

TEST_CASE(wrong_lines) {
    const struct { const char* text; const char* error; } all[] = {
        {"80003100 120 __start\n\nmain\n", "symbols: line 3 is no `address size name`: main"},
        {"80003100", "symbols: line 1 is no `address size name`: 80003100"},
        {"800031000 120 __start", "symbols: line 1 is no `address size name`: 800031000 120 __start"},
        {"__start = .init:0x80003100 // type:function", "symbols: line 1 is no `address size name`: __start = .init:0x80003100 // type:function"},
        {"__start = .init:here;", "symbols: line 1 is no `address size name`: __start = .init:here;"},
        {"__start = .init:0x80003100; // size:long", "symbols: line 1 is no `address size name`: __start = .init:0x80003100; // size:long"},
    };
    for (const auto& t : all) {
        std::vector<Symbol> symbols = {{1, 2, "from before", "", true, ""}};
        std::string error;
        CHECK(!parse_symbols(t.text, symbols, &error) && symbols.empty());
        CHECK_STR(error.c_str(), t.error);
    }
    std::vector<Symbol> symbols;
    CHECK(parse_symbols("", symbols, nullptr) && symbols.empty());
}
}  // namespace

TEST_MAIN_BEGIN
RUN(plain_list);
RUN(toolkit_list);
RUN(wrong_lines);
TEST_MAIN_END
