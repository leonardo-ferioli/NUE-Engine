// What write_analysis writes is read back as a configuration, and the analysis with it gives the same.
#pragma once

#include "analyse_support.hpp"

#include <cstdio>

namespace nue::legacy::mips::test {

inline std::string text_of(const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        char part[4096];
        while (const size_t n = std::fread(part, 1, sizeof part, f)) text.append(part, n);
        std::fclose(f);
    }
    return text;
}

// The lists of `analysis`, put into a configuration and read.
inline bool read_back(const Program& program, const Analysis& analysis, Config* config) {
    const std::string lists = "analyse_report_files/analysis.toml", whole = "analyse_report_files/game.toml";       // the folder is made by write_analysis
    if (!write_analysis(lists, program, analysis)) { std::printf("  cannot write %s\n", lists.c_str()); return false; }
    const std::string text = "[main]\nprogram = \"game.nmp\"\n" + text_of(lists);
    std::FILE* f = std::fopen(whole.c_str(), "wb");
    if (!f) return false;
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    std::string error;
    if (read_config(whole, config, &error)) return true;
    std::printf("  %s\n%s\n", error.c_str(), text.c_str());
    return false;
}

TEST_CASE(written_and_read_back) {
    for (const Profile profile : {Profile::r3000a, Profile::vr4300, Profile::r5900}) {
        const Everything e = everything(profile);
        const Result named = run_analysis(e.program);
        Config config;
        CHECK(read_back(e.program, named.analysis, &config));
        CHECK_EQ(config.functions.size(), named.analysis.functions.size());
        CHECK_EQ(config.jump_tables.size(), 1u);
        CHECK(config.jump_tables[e.jump] == e.targets);
        const Result again = run_analysis(stripped(e.program), config);
        CHECK(again.problems.empty());
        CHECK(same(named.analysis, again.analysis));
        for (size_t n = 0; n < again.analysis.functions.size() && n < named.analysis.functions.size(); ++n) CHECK_STR(again.analysis.functions[n].name.c_str(), named.analysis.functions[n].name.c_str());
    }
}

// Names of C++ and of other languages, and a function with a jump that was not understood: a comment beside it.
TEST_CASE(names_and_comments) {
    Assembler a(0x00100000);
    a.function("say \"hello\"\\\n\x01 caf\xC3\xA9");
    a.lw(t0, 0, a0);
    a.jr(t0); a.nop();
    a.end_function();
    const Program p = a.program(Profile::r5900, "names");
    const Result r = run_analysis(p);
    Config config;
    CHECK(read_back(p, r.analysis, &config));
    CHECK_EQ(config.functions.size(), 1u);
    if (config.functions.size() == 1) CHECK_STR(config.functions[0].name.c_str(), "say \"hello\"\\\n\x01 caf\xC3\xA9");
    CHECK(text_of("analyse_report_files/analysis.toml").find("0x00100004") != std::string::npos);
    CHECK(!write_analysis("analyse_report_files/game.toml/no/folder.toml", p, r.analysis));             // game.toml is a file
}

// Two overlays at one address: the lists cannot say whose an entry is, and it still comes out right.
TEST_CASE(overlays_read_back) {
    constexpr uint32_t kOverlay = 0x80200000;
    Program p;
    p.profile = Profile::r3000a;
    for (int n = 0; n < 2; ++n) {
        Assembler a(kOverlay);
        const auto table = a.label(), otherwise = a.label();
        const Assembler::Label c[2] = {a.label(), a.label()};
        a.function(n ? "second" : "first");
        a.sltiu(at, a0, 3); a.beq(at, zero, otherwise); a.sll(t0, a0, 2); a.lui_high(at, table); a.addu(at, at, t0); a.lw_low(t0, table, at); a.nop(); a.jr(t0); a.nop();
        a.bind(c[0]); a.jr(ra); a.addiu(v0, zero, 1);
        if (n) a.nop();
        a.bind(c[1]); a.jr(ra); a.addiu(v0, zero, 2);
        a.bind(otherwise); a.jr(ra); a.move(v0, zero);
        a.end_function();
        a.bind(table); a.pointer(c[n]); a.pointer(c[1 - n]); a.pointer(c[n]); a.word(0xFFFFFFFF);
        Program overlay = a.program(Profile::r3000a, "");
        p.sections.push_back(overlay.sections[0]);
        for (ProgramSymbol s : overlay.symbols) { s.section = uint32_t(n); p.symbols.push_back(s); }
    }
    const Result named = run_analysis(p);
    CHECK_EQ(named.analysis.functions.size(), 2u);
    Config config;
    CHECK(read_back(p, named.analysis, &config));
    const Result again = run_analysis(stripped(p), config);
    CHECK(again.problems.empty());
    CHECK(same(named.analysis, again.analysis));
    if (again.function(kOverlay, 0)) CHECK_STR(again.function(kOverlay, 0)->name.c_str(), "first");
    if (again.function(kOverlay, 1)) CHECK_STR(again.function(kOverlay, 1)->name.c_str(), "second");
}

}  // namespace nue::legacy::mips::test
