// What nue_sh_recomp writes about its analysis is a configuration: read back with the same program, it gives the same functions, jump tables and literals.
#include "analyse_programs.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

// Everything but how a function was found: the second time somebody named it.
static bool same_function(const GuestFunction& x, const GuestFunction& y) {
    if (x.section != y.section || x.address != y.address || x.name != y.name || x.labels != y.labels || x.targets != y.targets || x.idle != y.idle || x.nowhere != y.nowhere || x.inner != y.inner) return false;
    if (x.blocks.size() != y.blocks.size() || x.tables.size() != y.tables.size() || x.idle_if.size() != y.idle_if.size()) return false;
    for (size_t k = 0; k < x.blocks.size(); ++k) if (x.blocks[k].address != y.blocks[k].address || x.blocks[k].end != y.blocks[k].end) return false;
    for (size_t k = 0; k < x.tables.size(); ++k) {
        const JumpTable &s = x.tables[k], &t = y.tables[k];
        if (s.jump != t.jump || s.table != t.table || s.targets != t.targets || s.outside != t.outside || s.view != t.view || s.open != t.open) return false;
    }
    return true;
}

static void there_and_back(const char* what, const Program& program, Config config = {}) {
    const Looked first = look(program, config);
    const std::string name = std::string("nue_sh_analysis_") + what + "_" + profile_name(program.profile);
    std::string error;
    CHECK(program.save_file(name + ".nshp"));
    CHECK(recomp::write_analysis(name + ".analysis.toml", first.program, first.analysis));
    std::string text = "[main]\nprogram = \"" + name + ".nshp\"\n";
    {
        std::ifstream in(name + ".analysis.toml", std::ios::binary);
        text.append(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        std::ofstream out(name + ".toml", std::ios::binary);
        out << text;
    }
    Looked second;
    const bool read = recomp::read_config(name + ".toml", &second.config, &error) && recomp::read_program(second.config, &second.program, &error);
    CHECK(read);
    if (!read) { std::printf("    %s\n%s", error.c_str(), text.c_str()); return; }
    second.analysis = recomp::analyse(second.program, second.config, second.problems);
    CHECK_EQ(second.problems.list().size(), first.problems.list().size());

    const std::vector<GuestFunction> &x = first.analysis.functions, &y = second.analysis.functions;
    bool same = x.size() == y.size();
    for (size_t k = 0; same && k < x.size(); ++k) same = same_function(x[k], y[k]);
    CHECK(same);
    CHECK(first.analysis.changing_literals == second.analysis.changing_literals);
    for (size_t s = 0; s < first.analysis.used.size(); ++s) {
        CHECK_LIST(ranges(second.analysis.used[s]), ranges(first.analysis.used[s]));
        const Analysis::Coverage &c = first.analysis.coverage[s], &d = second.analysis.coverage[s];
        CHECK(c.code == d.code && c.literals == d.literals && c.tables == d.tables && c.unknown == d.unknown);
    }
    if (!same) { first.print(); second.print(); std::printf("%s", text.c_str()); }
    for (const char* end : {".nshp", ".toml", ".analysis.toml"}) std::remove((name + end).c_str());
}

TEST_CASE(read_back) {
    for (Profile p : kBoth) {
        there_and_back("guest", first_guest(p));
        there_and_back("tail", shared_tail(p, false));
        there_and_back("tail_behind", shared_tail(p, true));
        there_and_back("patched", patched_literal(p));
        there_and_back("ends", loose_ends(p));
    }
}

TEST_CASE(names_and_sections) {
    for (Profile p : kBoth) {
        // Two programs in the place of one another, a name that TOML has to be told about, and literals of another function.
        const uint32_t b = base_of(p), other = b + 0x1000;
        Assembler m(b, p), one(other, p), two(other, p);
        m.function("say \"no\" \\ once");
        m.push_pr(); m.literal(other, r1); m.jsr(r1); m.nop(); m.pop_pr(); m.rts(); m.nop();
        one.mov(1, r0); one.rts(); one.nop();
        two.mov(2, r0); two.mov(3, r1); two.rts(); two.nop();
        Program program = m.program("main");
        program.sections.push_back({"one", other, one.bytes(), true, false, {}});
        program.sections.push_back({"two", other, two.bytes(), true, false, {}});
        program.sections.push_back({"data", b + 0x4000, std::vector<uint8_t>(64, 0xFF), false, true, {}});
        there_and_back("sections", program);
    }
}

TEST_CASE(a_file_that_cannot_be_written) {
    const Looked l = look(first_guest(Profile::sh2));
    CHECK(!recomp::write_analysis("no/such/folder/analysis.toml", l.program, l.analysis));
}

TEST_MAIN_BEGIN
    RUN(read_back);
    RUN(names_and_sections);
    RUN(a_file_that_cannot_be_written);
TEST_MAIN_END
