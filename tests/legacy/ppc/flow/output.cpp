// The files the recompiler writes: which of them change when the program or what is known of it does, and what its report says.
#include "guest_asm.hpp"
#include "nue_test.h"
#include "recomp/unit.hpp"
#include "tool/report.hpp"

#include <fstream>
#include <iterator>
#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;
using namespace nue::legacy::ppc::tool;

namespace {
constexpr uint32_t kBase = 0x80003100, kFunctions = 40, kWords = 8;
const std::filesystem::path g_folder = std::filesystem::temp_directory_path() / "nue_test_legacy_ppc_output";

std::map<std::string, std::string> files() {
    std::map<std::string, std::string> all;
    for (const auto& f : std::filesystem::directory_iterator(g_folder / "out")) {
        std::ifstream in(f.path(), std::ios::binary);
        all[f.path().filename().string()] = std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    return all;
}
std::vector<std::string> recompile(const Program& p, uint32_t count, bool comments = false) {
    std::string error;
    CHECK(save(p, g_folder / "program", &error));
    Unit u;
    u.options.program = g_folder / "program";
    u.options.out = g_folder / "out";
    u.options.files = count;
    u.options.comments = comments;
    CHECK(open_program(u, &error));
    find_functions(u);
    CHECK(write_files(u, &error));
    if (!error.empty()) std::printf("  %s\n", error.c_str());
    return u.problems;
}
// 40 functions of 8 instructions. The first calls the last.
Program make() {
    Code c(Cpu::Gekko, kBase);
    for (uint32_t k = 0; k < kFunctions; ++k) {
        std::vector<Word> code(kWords - 1, i(Op::addi, 3, 3, int(k)));
        code.push_back(blr());
        if (k == 0) code = {mflr(0), i(Op::stwu, 1, -16, 1), bl("f39"), mtlr(0), i(Op::addi, 1, 1, 16), li(4, 0), li(5, 0), blr()};
        c.function("f" + std::to_string(k), code);
    }
    return c.program(kBase);
}
std::string name_of(uint32_t k) { char s[32]; std::snprintf(s, sizeof s, "guest_%08X", kBase + k * kWords * 4); return s; }

TEST_CASE(only_what_changed) {
    std::error_code ignored;
    std::filesystem::remove_all(g_folder, ignored);
    Program p = make();
    CHECK(recompile(p, 4).empty());
    const auto before = files();
    CHECK_EQ(before.size(), size_t(7));                                         // guest.0 to 3, the module, the header, the configuration
    CHECK(before.at("guest.0.cpp").find("PPC_FUNC(" + name_of(39) + ");") != std::string::npos);       // it calls it
    CHECK(before.at("guest.0.cpp").find(name_of(20)) == std::string::npos);                            // and does not know this one
    CHECK(before.at("guest.2.cpp").find("PPC_FUNC(" + name_of(20) + ") {") != std::string::npos);
    CHECK(before.at("guest.h").find("PPC_FUNC(" + name_of(20) + ");") != std::string::npos);
    char hash[32];
    std::snprintf(hash, sizeof hash, "0x%llXull", static_cast<unsigned long long>(code_hash(p)));
    CHECK(before.at("guest.module.cpp").find(hash) != std::string::npos);

    // Somebody finds a function in the middle of another: its file, the module and the header are new, and nothing else is.
    p.functions[15].size = 16;
    p.functions.push_back({kBase + 15 * kWords * 4 + 16, kPpcAbsolute, 16, "found"});
    CHECK(recompile(p, 4).empty());
    const auto after = files();
    std::string changed;
    for (const auto& [name, text] : after) if (before.count(name) == 0 || before.at(name) != text) changed += name + " ";
    CHECK_STR(changed.c_str(), "guest.1.cpp guest.h guest.module.cpp ");

    // Fewer files: those that are too many go.
    CHECK(recompile(p, 2).empty());
    CHECK_EQ(files().size(), size_t(5));
    CHECK(files().count("guest.2.cpp") == 0);
    recompile(p, 1, true);
    CHECK(files().at("guest.0.cpp").find("// addi r3, r3, 7") != std::string::npos);
    std::filesystem::remove_all(g_folder, ignored);
}
TEST_CASE(what_nothing_leads_to) {
    // Data between two functions that nobody told apart: it is no code, and no problem.
    Code c(Cpu::Gekko, kBase);
    c.function("start", {li(3, 1), blr(), raw(0), raw(1), raw(0xFFFFFFFF)});
    c.function("next", {blr()});
    CHECK(recompile(c.program(kBase), 1).empty());
    std::error_code ignored;
    std::filesystem::remove_all(g_folder, ignored);
}
TEST_CASE(the_report) {
    const auto kind_is = [](const char* problem, const char* kind) { const std::string is = kind_of(problem); CHECK_STR(is.c_str(), kind); };
    kind_is("80003100: cannot translate fmadds f1, f2, f3, f4", "cannot translate fmadds");
    kind_is("80003100: no instruction of gekko: ld r3, 8(r4)", "no instruction of gekko: ld");
    kind_is("80003100: no instruction: 0x00000001", "no instruction: 0x...");
    kind_is("80003100: a call to 80007000, where no function starts", "a call to ..., where no function starts");
    const std::string text = report({"80003100: a call to 80007000, where no function starts", "80003104: cannot translate sync", "80003108: cannot translate sync", "8000310C: cannot translate sync"}, 2);
    CHECK_STR(text.c_str(), "3 x cannot translate sync\n    80003104: cannot translate sync\n    80003108: cannot translate sync\n    ... and 1 more\n"
        "1 x a call to ..., where no function starts\n    80003100: a call to 80007000, where no function starts\n");
}
}  // namespace

TEST_MAIN_BEGIN
RUN(only_what_changed);
RUN(what_nothing_leads_to);
RUN(the_report);
TEST_MAIN_END
