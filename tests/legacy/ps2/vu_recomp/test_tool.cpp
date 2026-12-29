// What nue_ps2_vu_recomp does around the translation: folders of programs, files with VIF packets and .vutext sections, its configuration, and what it says about programs that can leave their translation.
#include "path_programs.hpp"

#include "config/config.hpp"
#include "nue_legacy/ps2/vu/reach.hpp"
#include "nue_legacy/ps2/vu_recomp/translate.hpp"
#include "nue_test.h"

#include <algorithm>
#include <filesystem>

using namespace vu_test;
using namespace nue::legacy::ps2::vu_recomp;
namespace fs = std::filesystem;

namespace {

// A folder that is empty when a test begins
std::string fresh(const char* name) {
    const fs::path folder = fs::current_path() / "nue_vu_recomp_tool" / name;
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder, ignored);
    return folder.generic_string();
}
void write_file(const std::string& path, const std::string& text) {
    if (std::FILE* const f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
    }
}

std::vector<uint8_t> bytes_of(Program p) {
    const std::vector<uint32_t>& words = p.words();
    std::vector<uint8_t> bytes(words.size() * 4);
    std::memcpy(bytes.data(), words.data(), bytes.size());
    return bytes;
}
ProgramCode program_code(Program p, uint32_t at = 0, unsigned unit = 1) {
    ProgramCode c;
    c.unit = unit;
    c.start = c.begin = at;
    c.code = bytes_of(std::move(p));
    c.name = program_name(unit, at, at, c.code);
    return c;
}

void add_word(std::vector<uint8_t>& to, uint32_t w) {
    for (int n = 0; n < 4; ++n) to.push_back(uint8_t(w >> 8 * n));
}
void add_bytes(std::vector<uint8_t>& to, const std::vector<uint8_t>& more, size_t from = 0, size_t count = ~size_t(0)) {
    to.insert(to.end(), more.begin() + ptrdiff_t(from), more.begin() + ptrdiff_t(std::min(more.size(), from + std::min(count, more.size()))));
}
constexpr uint32_t mpg(uint32_t address, uint32_t pairs) { return 0x4A000000 | (pairs & 255) << 16 | address / 8; }
constexpr uint32_t mscal(uint32_t address) { return 0x14000000 | address / 8; }

Program some_program() {
    Program p;
    const int again = p.here();
    p(MULA(xyzw, 1, 1), LQI(xyzw, 2, 1));
    p(MADD(xyzw, 3, 2, 2), ISUBIU(4, 4, 1));
    p(NOP);
    p(IBNE(4, 0, again));
    p(NOP);
    p.end();
    p(ADD(xyzw, 1, 1, 1), IADDIU(1, 1, 1));                      // where MSCNT goes on
    p.end();
    return p;
}

bool has(const std::vector<std::string>& notes, const char* text) {
    return std::any_of(notes.begin(), notes.end(), [&](const std::string& n) { return n.find(text) != std::string::npos; });
}
const ProgramCode* with_start(const std::vector<ProgramCode>& programs, uint32_t start) {
    for (const ProgramCode& p : programs) if (p.start == start) return &p;
    return nullptr;
}

}  // namespace

TEST_CASE(a_folder_of_programs) {
    const std::string folder = fresh("folder");
    const ProgramCode a = program_code(some_program(), 0x208), b = program_code(some_program(), 0x10, 0);
    for (const ProgramCode* p : {&a, &b, &a}) CHECK(write_program(folder, p->unit, p->start, p->begin, p->code));
    write_file(folder + "/" + a.name + ".targets", "0208 210\n1f8\n");
    write_file(folder + "/notes.txt", "nothing for the tool");
    std::vector<ProgramCode> programs;
    std::string error;
    CHECK(read_programs(folder, programs, error));
    CHECK_EQ(programs.size(), size_t(2));
    CHECK(programs[0].name == b.name && programs[0].unit == 0 && programs[0].start == 0x10 && programs[0].begin == 0x10 && programs[0].code == b.code && programs[0].targets.empty());
    CHECK(programs[1].name == a.name && programs[1].unit == 1 && programs[1].start == 0x208 && programs[1].code == a.code);
    CHECK(programs[1].targets == std::vector<uint32_t>({0x208, 0x210, 0x1F8}));
    // A file whose bytes are not those that its name was made of
    write_file(folder + "/" + a.name + ".bin", "something else..");
    programs.clear();
    CHECK(!read_programs(folder, programs, error));
    CHECK(error.find(a.name) != std::string::npos);
    CHECK(!read_programs(folder + "/nowhere", programs, error));
}

// A file as games have them: packets for the VIF in the middle of other data. The program is in two packets, and there is one word that only looks like a packet
TEST_CASE(packets_in_a_file) {
    const std::vector<uint8_t> code = bytes_of(some_program());
    const uint32_t pairs = uint32_t(code.size() / 8);
    std::vector<uint8_t> file;
    for (int n = 0; n < 5; ++n) add_word(file, 0x12345678);
    add_word(file, mpg(0x100, 6));
    add_bytes(file, code, 0, 48);
    add_word(file, 0);                                           // the VIF's word for nothing, and a DMA tag
    add_word(file, 0x10000005);
    add_word(file, mpg(0x100 + 48, pairs - 6));
    add_bytes(file, code, 48);
    add_word(file, mscal(0x100));
    add_word(file, 0x17000000);                                  // MSCNT
    add_word(file, mpg(0x400, 5));                               // behind it there is no code
    for (int n = 0; n < 12; ++n) add_word(file, 0xFFFFFFFF);
    add_word(file, mscal(0x108));
    ScanOptions options;
    ScanResult r = scan(file, options);
    CHECK_EQ(r.packets, 2u);
    CHECK_EQ(r.sections, 0u);
    CHECK(r.continues);
    CHECK_EQ(r.programs.size(), size_t(2));                      // from its beginning, where the first MSCAL starts it too, and from the second pair
    const ProgramCode *const first = with_start(r.programs, 0x100), *const second = with_start(r.programs, 0x108);
    CHECK(first && second);
    if (!first || !second) return;
    CHECK(first->begin == 0x100 && first->code == code && first->unit == 1);
    CHECK(second->begin == 0x100 && second->code == code);
    add_continuations(r.programs);
    CHECK(with_start(r.programs, 0x100 + 7 * 8));                // behind the first end: 5 pairs, and the two of p.end()
    CHECK(!with_start(r.programs, 0x100 + 10 * 8));               // behind the second one there is nothing
    options.find_starts = false;
    options.starts = {0x110, 0x3000};
    r = scan(file, options);
    CHECK(r.programs.size() == 2 && with_start(r.programs, 0x100) && with_start(r.programs, 0x110));
    // Unit 0 has 4 KiB, and starts its programs with vcallms
    file.clear();
    add_word(file, mpg(0x80, pairs));
    add_bytes(file, code);
    add_word(file, 0x4A000038 | (0x88 / 8) << 6);
    options = {};
    options.unit = 0;
    r = scan(file, options);
    CHECK(r.programs.size() == 2 && with_start(r.programs, 0x80) && with_start(r.programs, 0x88) && r.programs[0].unit == 0);
}

// An ELF with a section .vutext that has only the code, as assemblers leave it
TEST_CASE(sections_of_an_elf) {
    const std::vector<uint8_t> code = bytes_of(some_program());
    const std::string names = std::string("\0.vutext\0.text\0.names\0", 22);
    std::vector<uint8_t> file = {0x7F, 'E', 'L', 'F', 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint32_t code_at = 52, text_at = code_at + uint32_t(code.size()), names_at = text_at + 16, headers_at = names_at + 24;
    add_word(file, 2 | 8 << 16);                                 // an executable for MIPS
    for (const uint32_t w : {1u, 0u, 0u, headers_at, 0x20924000u}) add_word(file, w);
    add_word(file, 52);                                          // how large this header is; no segments
    add_word(file, 40 << 16);                                    // a header of a section, how many there are, and the one with their names
    add_word(file, 4 | 3 << 16);
    CHECK_EQ(file.size(), size_t(52));
    add_bytes(file, code);
    for (const uint32_t w : {mscal(0x8), 0x4A000038u | 0x10 / 8 << 6, 0x03E00008u, 0u}) add_word(file, w);                    // code of the EE: no word here is one for the VIF
    file.insert(file.end(), names.begin(), names.end());
    file.resize(headers_at);
    const auto header = [&](uint32_t name, uint32_t type, uint32_t flags, uint32_t at, uint32_t size) { for (const uint32_t w : {name, type, flags, 0u, at, size, 0u, 0u, 8u, 0u}) add_word(file, w); };
    header(0, 0, 0, 0, 0);
    header(1, 1, 6, code_at, uint32_t(code.size()));
    header(9, 1, 6, text_at, 16);
    header(15, 3, 0, names_at, uint32_t(names.size()));
    ScanOptions options;
    options.unit = 0;
    const ScanResult r = scan(file, options);
    CHECK_EQ(r.sections, 1u);
    CHECK_EQ(r.packets, 0u);
    CHECK(r.programs.size() == 2 && with_start(r.programs, 0) && with_start(r.programs, 0x10));
    if (!r.programs.empty()) CHECK(r.programs[0].code == code);
}

TEST_CASE(configurations) {
    const std::string folder = fresh("config");
    const auto read = [&](const std::string& text, Config& c, std::string& error) {
        write_file(folder + "/x.toml", text);
        return read_config(folder + "/x.toml", c, error);
    };
    Config c;
    std::string error;
    CHECK(read("[main]\nname = \"game\"\nprograms = [\"a\", \"../b\"]\nfiles = 3\nstates = 5\nwaits = 0\n[[scan]]\nfile = \"game.elf\"\nunit = 0\nstarts = [0x10, 32]\nfind_starts = false\nsave = \"a\"\n"
               "[[program]]\nname = \"vu1_0040\"\ntargets = [0x180]\n[[program]]\nname = \"vu0\"\nskip = true\n", c, error));
    CHECK(c.name == "game" && c.options.prefix == "game_" && c.output == folder + "/generated" && c.files == 3 && c.options.states == 5 && c.options.waits == 1 && c.options.nodes == TranslateOptions{}.nodes);
    CHECK(c.programs.size() == 2 && c.programs[0] == folder + "/a" && c.programs[1] == folder.substr(0, folder.size() - 6) + "b");
    CHECK(c.scans.size() == 1 && c.scans[0].file == folder + "/game.elf" && c.scans[0].save == folder + "/a" && c.scans[0].options.unit == 0 && !c.scans[0].options.find_starts);
    CHECK(c.scans[0].options.starts == std::vector<uint32_t>({0x10, 32}));
    CHECK(c.notes.size() == 2 && c.notes[0].targets == std::vector<uint32_t>({0x180}) && !c.notes[0].skip && c.notes[1].skip);
    CHECK(read("[main]\nname = \"g\"\nprefix = \"\"\noutput = \"out\"\nprograms = \"one\"\n", c, error) && c.options.prefix.empty() && c.programs.size() == 1 && c.output == folder + "/out");
    CHECK(!read("[main]\nname = \"g\"\n", c, error));            // nothing to translate
    CHECK(!read("[main]\nname = \"1g\"\nprograms = \"one\"\n", c, error));
    CHECK(!read("[main]\nprefix = \"a-\"\nprograms = \"one\"\n", c, error));
    CHECK(!read("[main]\nprograms = \"one\"\n[[scan]]\nunit = 1\n", c, error));
    CHECK(!read("[[program]]\nskip = true\n", c, error));
    CHECK(!read("[main\n", c, error));
    CHECK(!error.empty());
}

TEST_CASE(what_a_translation_says) {
    // A program without anything special never leaves its translation
    ProgramCode p = program_code(some_program(), 0x40);
    Translation t = translate(p, {.prefix = "x_"});
    CHECK(t.function == "x_" + p.name && t.start == 0x40 && t.begin == 0x40 && t.bytes == 7 * 8 && t.pairs == 7 && t.nodes >= 7 && t.blocks >= 2);
    CHECK(t.notes.empty() && t.over == 0 && t.open_jumps == 0 && t.missing == 0);
    CHECK(t.text.find("[[gnu::flatten]] uint32_t x_" + p.name + "(VectorUnit& unit)") == 0);
    // Too little room: a loop that finds another state on its second round
    TranslateOptions tight;
    tight.states = 1;
    t = translate(program_code(path_program("quotient_in_a_loop").program), tight);
    CHECK(t.over > 0 && has(t.notes, "states") && !t.text.empty());
    // A jump through a register that nobody knows; the same with one place known
    PathProgram table = path_program("table");
    p = program_code(table.program, table.at);
    CHECK_EQ(translate(p).open_jumps, 1u);
    CHECK(has(translate(p).notes, "a jump through a register"));
    const unsigned without = translate(p).pairs;
    p.targets = table.targets;
    CHECK_EQ(translate(p).pairs, without + 1 + 3 * kKnownCases); // the slot of the jump, and the cases
    // Code that the file does not have
    p = program_code(some_program());
    p.code.resize(4 * 8);
    t = translate(p);
    CHECK(t.missing > 0 && has(t.notes, "does not have it"));
    p.start = 0x1000;
    t = translate(p);
    CHECK(t.text.empty() && has(t.notes, "no code at its start"));
    // Words that are no instruction, and one of the other unit
    Program odd;
    odd(UpperWord{0x30}, XGKICK(1));
    odd(NOP, LowerWord{0x06000000});
    odd.end();
    t = translate(program_code(odd, 0, 0));
    CHECK(t.notes.size() == 3 && has(t.notes, "upper half") && has(t.notes, "lower half") && has(t.notes, "unit 1"));
    CHECK(!t.text.empty());
}

TEST_CASE(files_for_the_port) {
    std::vector<Translation> all;
    for (const uint32_t at : {0x0u, 0x40u, 0x40u, 0x80u}) all.push_back(translate(program_code(some_program(), at)));
    std::vector<OutputFile> files = output(all, "game");
    CHECK(files.size() == 2 && files[0].name == "game.h" && files[1].name == "game.cpp");
    CHECK(files[0].text.find("extern const std::span<const nue::legacy::ps2::VectorUnit::Native> game_programs;") != std::string::npos);
    size_t functions = 0;
    for (size_t at = 0; (at = files[1].text.find("[[gnu::flatten]]", at)) != std::string::npos; ++at) ++functions;
    CHECK_EQ(functions, size_t(3));                              // the third is the second once more
    files = output(all, "game", 2);
    CHECK(files.size() == 4 && files[2].name == "game.0.cpp" && files[3].name == "game.1.cpp");
    CHECK(files[1].text.find("[[gnu::flatten]]") == std::string::npos && files[2].text.find(all[0].function) != std::string::npos && files[3].text.find(all[1].function) != std::string::npos);
    CHECK(output({}, "none")[1].text.find("none_programs = {}") != std::string::npos);
    // The same program without and with the targets of its jump: both fit, and the one that knows more stands first
    const PathProgram table = path_program("table");
    ProgramCode p = program_code(table.program, table.at);
    const Translation less = translate(p, {.prefix = "less_"});
    p.targets = table.targets;
    const std::vector<OutputFile> ordered = output({less, translate(p, {.prefix = "more_"})}, "table");
    const size_t begin = ordered[1].text.find("kPrograms[]"), first = ordered[1].text.find(", more_", begin), second = ordered[1].text.find(", less_", begin);
    CHECK(begin != std::string::npos && first != std::string::npos && second != std::string::npos && first < second);
    const std::string folder = fresh("output") + "/deeper";
    std::string error;
    CHECK(write_files(folder, files, error));
    CHECK_EQ(uint64_t(fs::file_size(folder + "/game.1.cpp")), uint64_t(files[3].text.size()));
}

TEST_MAIN_BEGIN
RUN(a_folder_of_programs);
RUN(packets_in_a_file);
RUN(sections_of_an_elf);
RUN(configurations);
RUN(what_a_translation_says);
RUN(files_for_the_port);
TEST_MAIN_END
