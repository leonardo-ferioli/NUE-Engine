// The way of a function that the analysis missed: the interpreter runs it, a32_write_misses names it, the recompiler reads that file and finds it, and the next build has it. The program
// has a function that nothing in it points to, because the address is only made while it runs.
#include "../guest.hpp"
#include "a32/switches/analysis.hpp"

#include <fstream>

using namespace nue::legacy::arm;
using interp_test::Guest;

static uint32_t g_hidden;
A32_FUNC(caller) {                                              // what the recompiler makes of the first function: it calls the address that it is given
    c.r[13] -= 4;
    A32_STR(c.r[13], c.r[14]);
    A32_CALL_KEY(a32_key(c.r[1]), interp_test::kCode + 12);
    c.r[14] = A32_LDR(c.r[13]);
    c.r[13] += 4;
    A32_RETURN(c.r[14]);
}

static void round_trip(Isa isa, const std::filesystem::path& folder) {
    arm_test::A32Asm a(interp_test::kCode);
    a.push(0x4000);
    a.mov(14, arm_test::reg(15));
    a.bx(1);
    a.pop(0x4000);
    a.bx(14);
    a.word(0xE7F000F0);                                         // not a function: whoever decodes on from the one before would see it
    a.label("hidden");
    a.t_lsl(0, 0, 1);
    a.t_add(0, 1);
    a.t_bx(14);
    g_hidden = a.address("hidden") | 1;
    Program p = analysis_test::program(a, isa, interp_test::kCode);
    p.functions.push_back({interp_test::kCode, 0, "caller", false});

    const analysis_test::Found before = analysis_test::analysed(p);
    CHECK(before.clean() && before.at(interp_test::kCode) && !before.at(g_hidden));

    Guest g(isa);
    std::copy(p.segments[0].bytes.begin(), p.segments[0].bytes.end(), g.ram.begin() + std::ptrdiff_t(interp_test::kCode - hand::kRam));
    g.code.set(interp_test::kCode, &caller);
    CHECK_EQ(g.call(interp_test::kCode, {20, g_hidden}), 41u);

    std::filesystem::create_directories(folder);
    a32_write_misses((folder / "misses.txt").string().c_str());
    std::ofstream(folder / "options.toml") << "program = \".\"\nout = \".\"\nentries_file = \"misses.txt\"\n";
    tool::Options options;
    std::string error;
    CHECK(tool::read_options(folder / "options.toml", options, &error));
    if (!error.empty()) std::printf("  %s\n", error.c_str());
    CHECK(options.entries == std::set<uint64_t>{g_hidden});

    const analysis_test::Found after = analysis_test::analysed(p, options);
    CHECK(after.clean() && after.at(interp_test::kCode) && after.at(g_hidden) && !after.at(g_hidden)->guess);
    tool::Unit unit;
    unit.program = p;
    unit.options = options;
    tool::a32::translate(unit);
    CHECK(unit.problems.empty() && std::any_of(unit.entries.begin(), unit.entries.end(), [](const tool::Entry& e) { return e.key == g_hidden; }));
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    round_trip(Isa::V4T, "nue_test_legacy_arm_interp_loop.files");
    round_trip(Isa::V5TE, "nue_test_legacy_arm_interp_loop.files");
    round_trip(Isa::V6K, "nue_test_legacy_arm_interp_loop.files");
    std::filesystem::remove_all("nue_test_legacy_arm_interp_loop.files");
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
