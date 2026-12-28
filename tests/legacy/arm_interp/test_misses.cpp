// What a32_write_misses writes: each key once whoever interpreted it, in the order of the addresses, with the state in bit 0 and a remark where one comes back from a call. That the
// recompiler takes the file is in loop/run.cpp.
#include "guest.hpp"

#include <fstream>
#include <iterator>
#include <thread>

using namespace interp_test;

constexpr const char* kFile = "nue_test_legacy_arm_interp_misses.txt";
static std::vector<std::string> written() {
    a32_write_misses(kFile);
    std::ifstream in(kFile, std::ios::binary);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    in.close();
    std::remove(kFile);
    return lines;
}

TEST_CASE(places) {
    CHECK(written().size() == 1);                               // the line for the reader
    Guest g(Isa::V5TE);
    const A32Asm a = g.put([](A32Asm& b) {
        b.label("outer");                                       // calls inner twice, thumb by name and helper through a pointer; its loop is no function
        b.push(0x4010);
        b.mov(4, imm(2));
        b.label("again");
        b.bl("inner");
        b.label("behind_bl");
        b.subs(4, 4, imm(1));
        b.b("again", NE);
        b.blx("thumb");
        b.label("behind_blx");
        b.adr(3, "helper", 1);
        b.blx_reg(3);
        b.label("behind_blx_reg");
        b.pop(0x8010);
        b.label("inner");
        b.add(0, 0, imm(1));
        b.bx(14);
        b.label("thumb");
        b.t_add(0, 10);
        b.t_push(0, true);
        b.t_bl("helper");
        b.label("behind_t_bl");
        b.t_pop(0, true);
        b.label("helper");
        b.t_add(0, 100);
        b.t_bx(14);
        b.align(4);
        b.label("tail");                                        // jumps to a function that would return to the same caller: the interpreter says so and goes on
        b.adr(3, "target");
        b.bx(3);
        b.label("target");
        b.add(0, 0, imm(7));
        b.bx(14);
    });
    CHECK_EQ(g.call(a.address("outer"), {0}), 2u + 110 + 100);
    const auto line = [&](const char* name, uint32_t thumb = 0, const char* behind = "") {
        char text[16];
        std::snprintf(text, sizeof text, "%08x", a.address(name) | thumb);
        return std::string(text) + behind;
    };
    std::vector<std::string> lines = written();
    std::vector<std::string> wanted = {"# what nue::legacy::arm::a32_interpret ran, for entries_file of nue_arm_recomp", line("outer"), line("inner"), line("thumb", 1), line("helper", 1)};
    CHECK(lines == wanted);
    CHECK_EQ(g.call(a.address("outer"), {0}), 212u);            // nothing new the second time
    CHECK(written() == wanted);

    // Somebody goes to the middle of a function, as a thread's scheduler or longjmp does: behind a call the place is an instruction like others, and no function begins there.
    constexpr const char* kBehind = "  behind a call: landing_points says the same and leaves the function whole";
    CHECK_EQ(g.call(a.address("tail"), {5}), 12u);
    g.set_word(kStackTop - 8, 0);
    g.set_word(kStackTop - 4, kA32HostKey);
    const auto middle = [&](const char* name, uint32_t thumb, uint32_t words) {
        g.c.r[13] = kStackTop - 4 * words;
        g.c.r[14] = kA32HostKey;
        CHECK(a32_run(g.c, nullptr, a.address(name) | thumb, kA32HostKey));
    };
    g.c.r[4] = 1;
    middle("behind_bl", 0, 2);
    middle("behind_blx", 0, 2);
    middle("behind_blx_reg", 0, 2);
    middle("behind_t_bl", 1, 1);
    wanted = {wanted[0], line("outer"), line("behind_bl", 0, kBehind), line("behind_blx", 0, kBehind), line("behind_blx_reg", 0, kBehind), line("inner"), line("thumb", 1),
              line("behind_t_bl", 1, kBehind), line("helper", 1), line("tail"), line("target")};
    lines = written();
    CHECK(lines == wanted);
    if (lines != wanted) for (const std::string& l : lines) std::printf("  %s\n", l.c_str());
}

// Several processors at once, and more places than the list has room for: it stays a list of different keys, and the guest runs on.
TEST_CASE(many) {
    const auto all = [](uint32_t from, uint32_t count) {
        Guest g(Isa::V4T);
        for (uint32_t at = 0; at < count * 4; at += 4) g.set_word(kRam + from + at, 0xE12FFF1E);            // bx lr
        uint32_t wrong = 0;
        for (uint32_t at = 0; at < count * 4; at += 4) wrong += a32_call(g.c, nullptr, kRam + from + at, {at}) != at;
        return wrong;
    };
    uint32_t wrong[4] = {};
    std::vector<std::thread> threads;
    for (uint32_t& w : wrong) threads.emplace_back([&w, &all] { w = all(0x10000, 3000); });
    for (std::thread& t : threads) t.join();
    CHECK(wrong[0] + wrong[1] + wrong[2] + wrong[3] == 0);
    std::vector<std::string> lines = written();
    CHECK_EQ(lines.size(), size_t(1 + 10 + 3000));
    CHECK(std::adjacent_find(lines.begin(), lines.end()) == lines.end());

    CHECK_EQ(all(0x20000, 40000), 0u);
    lines = written();
    CHECK(lines.size() > 20000 && lines.size() < 32768);
    CHECK(std::is_sorted(lines.begin() + 1, lines.end()));
}

TEST_CASE(no_such_folder) { a32_write_misses("nue_no_such_folder/misses.txt"); }                            // an error in the log, and the game goes on

TEST_MAIN_BEGIN
RUN(places);
RUN(many);
RUN(no_such_folder);
TEST_MAIN_END
