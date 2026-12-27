// The report of a run, given back as configuration, finds the same functions, the same tables and the same bodies, also when nothing is searched for any more. And the
// configuration itself: files that include others, reasons, what is refused.
#include "analysis/program.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace analysis_test;

namespace {
struct Folder {
    std::filesystem::path path;
    explicit Folder(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::error_code code;
        std::filesystem::remove_all(path, code);
        std::filesystem::create_directories(path, code);
    }
    ~Folder() { std::error_code code; std::filesystem::remove_all(path, code); }
    void write(const char* name, const std::string& text) const { std::ofstream(path / name, std::ios::binary) << text; }
    std::string read(const char* name) const { std::ifstream in(path / name, std::ios::binary); std::stringstream s; s << in.rdbuf(); return s.str(); }
};

// Something of everything the analysis finds.
void fill(Made& m) {
    Asm& a = m.code;
    m.unit.program.imports.push_back({0x30000, "test:exit", false, false});
    main_of(a, {"choose", "guess", "leaves"});
    a.label("choose");
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 4);
    a.jcc(kAbove, "c1");
    a.raw({0x0F, 0xB6, 0x88}); a.address("bytes");
    jump_table(a, kEcx, "table");
    block(a, "c0", 1);
    block(a, "c1", 2);
    a.align(4);
    words(a, "table", {"c0", "c1"});
    a.label("bytes");
    a.raw({1, 0, 0, 1, 0});
    a.align(16);
    a.label("guess");
    mov(a, eax, mem(esp, 4));
    jump_table(a, kEax, "guess.table");
    block(a, "g0", 3);
    a.label("g1");
    a.op(ZYDIS_MNEMONIC_INC, {ecx});
    a.label("g1.middle");
    a.op(ZYDIS_MNEMONIC_DEC, {ecx});
    a.jcc(kNotZero, "g1");
    a.ret();
    a.align(4);
    words(a, "guess.table", {"g0", "g1"});
    a.align(16);
    a.label("leaves");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "leaves.good");
    a.call("exit");
    a.label("leaves.good");
    a.push_label("callback");
    a.push_label("elsewhere");
    a.ret();
    a.align(16);
    a.label("exit");
    a.call_slot(0x30000);
    a.align(16);
    block(a, "callback", 4);
    a.op(ZYDIS_MNEMONIC_INC, {edx});                                            // nothing ends before the next one
    block(a, "elsewhere", 5);
    a.align(16);
    block(a, "v0", 6);
    a.align(16);
    a.label("lost");
    a.call("found");
    a.ret();
    a.align(16);
    a.label("spare");
    a.raw({0x33, 0xC0, 0xC3, 0xD9, 0xEE});
    a.align(16);
    block(a, "found", 7);
    m.data.word(0);
    words(m.data, "vtable", {"v0", "g1.middle"});
}

bool equal(const Unit& a, const Unit& b) {
    bool same = a.functions.size() == b.functions.size() && a.no_return == b.no_return && a.breakpoints == b.breakpoints && a.jump_tables.size() == b.jump_tables.size();
    if (!same) std::printf("  %zu and %zu functions, %zu and %zu that do not come back, %zu and %zu tables\n", a.functions.size(), b.functions.size(), a.no_return.size(), b.no_return.size(),
        a.jump_tables.size(), b.jump_tables.size());
    for (const auto& [address, f] : a.functions) {
        const Function* g = b.function_at(address);
        if (g && g->start == f.start && g->code == f.code && g->labels == f.labels && g->name == f.name) continue;
        std::printf("  %08X differs: %s, then %s\n", unsigned(address), start_name(f.start), g ? start_name(g->start) : "nothing");
        same = false;
    }
    for (const auto& [at, t] : a.jump_tables) {
        const auto u = b.jump_tables.find(at);
        if (u != b.jump_tables.end() && u->second.targets == t.targets && u->second.bytes == t.bytes && u->second.bounded == t.bounded) continue;
        std::printf("  the table of %08X differs\n", unsigned(at));
        same = false;
    }
    return same;
}

// As the tool does it.
bool run(Unit& unit, const std::filesystem::path& toml) {
    std::string error;
    if (!read_options(toml, unit.options, &error) || !open_program(unit, &error)) { std::printf("  %s\n", error.c_str()); return false; }
    find_functions(unit);
    if (!write_report(unit, &error)) { std::printf("  %s\n", error.c_str()); return false; }
    for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
    return unit.problems.empty();
}
}  // namespace

TEST_CASE(given_back) {
    const Folder folder("nue_x86_analysis_report");
    Made m;
    fill(m);
    m.link();
    std::string error;
    CHECK(nue::legacy::x86::save(m.unit.program, folder.path / "program", &error));
    folder.write("first.toml", "[main]\nprogram = \"program\"\nout = \"code\"\nreport = \"found.toml\"\n");
    folder.write("again.toml", "[main]\nprogram = \"program\"\nout = \"code\"\nreport = \"found_again.toml\"\ninclude = [\"found.toml\"]\n");
    folder.write("frozen.toml", "[main]\nprogram = \"program\"\nout = \"code\"\nreport = \"found_frozen.toml\"\ninclude = [\"found.toml\"]\n[analysis]\npointers = false\ngaps = false\n");
    CHECK(run(m.unit, folder.path / "first.toml"));
    CHECK(m.functions({{"main", Start::Entry}, {"choose", Start::Called}, {"guess", Start::Called}, {"leaves", Start::Called}, {"exit", Start::Called}, {"callback", Start::Pointer},
        {"elsewhere", Start::Tail}, {"v0", Start::Pointer}, {"g1.middle", Start::Pointer}, {"lost", Start::Gap}, {"found", Start::Called}, {"spare", Start::Gap}}));
    CHECK_EQ(m.unit.jump_tables.size(), size_t(2));
    Unit again, frozen;
    CHECK(run(again, folder.path / "again.toml"));
    CHECK(equal(m.unit, again));
    CHECK(run(frozen, folder.path / "frozen.toml"));
    CHECK(equal(m.unit, frozen));
    const std::string text = folder.read("found.toml");
    CHECK(!text.empty() && text == folder.read("found_again.toml") && text == folder.read("found_frozen.toml"));
    CHECK(text.find("bounded = false") != std::string::npos && text.find("found = \"gap\"") != std::string::npos);
    if (nue_test::failures()) std::printf("%s\n", text.c_str());

    // A correction: the last of two files counts, and the function that a word of data named is none.
    std::string less = text;
    char address[16];
    std::snprintf(address, sizeof(address), "0x%08X", unsigned(m.at("lost")));
    const size_t at = less.find(std::string("[[function]]\naddress = ") + address);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) less.erase(at, less.find("[[function]]", at + 4) - at);
    folder.write("corrected.toml", less);
    folder.write("last.toml", "[main]\nprogram = \"program\"\nout = \"code\"\nreport = \"found_last.toml\"\ninclude = [\"corrected.toml\"]\n[analysis]\npointers = false\ngaps = false\n");
    Unit last;
    CHECK(run(last, folder.path / "last.toml"));
    CHECK(!last.functions.contains(m.at("lost")) && last.functions.size() + 1 == m.unit.functions.size());
}

TEST_CASE(counts) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"choose"});                                                     // 6 bytes, 10 of padding
    a.label("choose");
    compare(a, kEax, 1);                                                        // 3
    a.jcc(kAbove, "c1");                                                        // 6
    jump_table(a, kEax, "table");                                               // 7
    block(a, "c0", 1);                                                          // 6
    block(a, "c1", 2);                                                          // 6
    words(a, "table", {"c0", "c1"});                                            // 8
    a.raw({0xCC, 0x90, 0x06, 0x07});                                            // 2 of padding, 2 that nobody knows
    m.analyse();
    const std::string line = summary(m.unit);
    CHECK_STR(line.c_str(), "functions: 1 entry 1 called; 0 do not return; 1 jump tables, 0 of them with a guessed end; code sections: 34 bytes of instructions, 8 of data, "
        "12 of padding, 2 not reached");
}

TEST_CASE(configuration) {
    const Folder folder("nue_x86_analysis_configuration");
    folder.write("console.toml", "[memory]\nhigh = 0xF0000000\nalias_size = 0x100\n[analysis]\nno_return = [0x10]\n[[function]]\naddress = 0x20\nfound = \"pointer\"\n[[function]]\naddress = 0x30\nsize = 8\n");
    folder.write("title.toml", "[main]\nprogram = \"p\"\nout = \"o\"\nfiles = 3\ncomments = true\ninclude = [\"console.toml\"]\n[memory]\nalias_size = 0x200\n[analysis]\nno_return = [0x11]\ngaps = false\n"
        "[[function]]\naddress = 0x20\nsize = 4\n[[jump_table]]\nat = 0x40\ntargets = [0x50, 0x60]\nbytes = [[0x44, 0x4C]]\nbounded = false\n");
    folder.write("loop.toml", "[main]\nprogram = \"p\"\nout = \"o\"\ninclude = [\"loop.toml\"]\n");
    folder.write("reason.toml", "[main]\nprogram = \"p\"\nout = \"o\"\n[[function]]\naddress = 1\nfound = \"luck\"\n");
    folder.write("nothing.toml", "[main]\nprogram = \"p\"\n");
    folder.write("wrong.toml", "[main\n");
    Options o;
    std::string error;
    CHECK(read_options(folder.path / "title.toml", o, &error));
    CHECK(o.program == folder.path / "p" && o.out == folder.path / "o" && o.files == 3 && o.comments && !o.allow_unresolved);
    CHECK(o.high == 0xF0000000 && o.alias_size == 0x200 && o.pointers && !o.gaps);
    CHECK(o.no_return == (std::set<uint32_t>{0x10, 0x11}));
    CHECK(o.functions == (std::map<uint32_t, uint32_t>{{0x20, 4}, {0x30, 8}}) && o.found.empty());
    CHECK(o.jump_tables.size() == 1 && o.jump_tables.contains(0x40));
    if (o.jump_tables.contains(0x40)) {
        const JumpTable& t = o.jump_tables.at(0x40);
        CHECK(t.targets == (std::vector<uint32_t>{0x50, 0x60}) && t.bytes.size() == 1 && t.bytes[0].first == 0x44 && t.bytes[0].second == 0x4C && !t.bounded);
    }
    const auto refuses = [&](const char* name, const char* why) {
        Options none;
        error.clear();
        const bool read = read_options(folder.path / name, none, &error);
        if (read || error.find(why) == std::string::npos) std::printf("  %s: %s\n", name, error.c_str());
        return !read && error.find(why) != std::string::npos;
    };
    CHECK(refuses("loop.toml", "includes itself"));
    CHECK(refuses("reason.toml", "\"luck\""));
    CHECK(refuses("nothing.toml", "needs program and out"));
    CHECK(refuses("wrong.toml", "line 1"));
    CHECK(refuses("none.toml", "none.toml"));
}

TEST_MAIN_BEGIN
    RUN(given_back);
    RUN(counts);
    RUN(configuration);
TEST_MAIN_END
