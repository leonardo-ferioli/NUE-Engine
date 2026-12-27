// Programs and configurations that the recompiler has to refuse.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>
#include <fstream>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    bool ok = true;
    const auto write = [&](const std::string& name, const std::string& text) {
        std::ofstream out(folder / (name + ".toml"), std::ios::binary);
        out << text;
        out.close();
        ok = ok && bool(out);
    };
    // A program of one function, under the name of its case
    const auto program = [&](const std::string& name, const std::vector<Word>& code, const std::string& more = "") {
        Code c(Cpu::Gekko, 0x80003100);
        const Program p = c.program(c.function(name, code));
        std::string error;
        if (!save(p, folder / name, &error)) { std::fprintf(stderr, "%s\n", error.c_str()); ok = false; }
        write(name, "[main]\nprogram = \"" + name + "\"\nout = \"" + name + "_out\"\n" + more);
    };
    program("word", {raw(1), blr()});
    program("wide", {li(3, 0), i(Op::ld, 3, 8, 4), blr()});
    program("away", {raw(0x48000000 | (0x80007000 - 0x80003100))});
    program("call_away", {mflr(0), raw(0x48000001 | (0x80007000 - 0x80003104)), mtlr(0), blr()});
    program("counted", {i(Op::bcctr, {16, 0}), blr()});
    program("fine", {blr()});
    const std::string fine = "[main]\nprogram = \"fine\"\nout = \"fine_out\"\n";
    write("bad_key", fine + "pol_loops = true\n");
    write("bad_function_key", fine + "[[function]]\nadress = 0x80003100\nsize = 4\n");
    write("bad_table", fine + "[mian]\nfiles = 1\n");
    write("bad_value", fine + "files = \"many\"\n");
    write("too_large", fine + "slow_above = 0x100000000\n");
    write("bad_entry", fine + "[[function]]\naddress = 0x80003100\nentries = [0x80003200]\n");
    write("nothing", "[main]\nprogram = \"there_is_none\"\nout = \"none_out\"\n");
    return ok ? 0 : 1;
}
