// Which executables a disc has, and the names their recompiled code gets.
#include "disc_builder.hpp"
#include "nue_legacy/xbox/loader/disc_programs.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

static std::string programs(const std::vector<std::string>& files, const std::string& prefix = {}) {
    DiscBuilder d;
    for (const std::string& f : files) d.file(f, pattern(10, 1));
    d.folder("folder.xbe");                                                     // not a file
    const MemoryImage image{d.build()};
    Disc disc;
    CHECK(Disc::open(image.reader(), image.size(), disc));
    std::string s;
    for (const DiscProgram& p : find_programs(disc, prefix)) {
        CHECK(p.file && disc.path(*p.file) == p.path);
        s += p.path + "=" + p.name + " ";
    }
    return s;
}

static bool is(const std::string& got, const std::string& expected) {
    if (got != expected) std::printf("  got: %s\n", got.c_str());
    return got == expected;
}

TEST_CASE(names) {
    CHECK(is(programs({"readme.txt", "xbe", ".xbe", "default.xbe.bak"}), ""));
    CHECK(is(programs({"DEFAULT.XBE", "a.txt"}), "DEFAULT.XBE=default "));
    CHECK(is(programs({"a.xbe", "default.xbe", "Media/Game.xbe"}), "default.xbe=default Media/Game.xbe=game a.xbe=a "));
    CHECK(is(programs({"a.xbe", "default.xbe"}, "mine"), "default.xbe=mine_default a.xbe=mine_a "));
}

TEST_CASE(identifiers) {
    CHECK(is(programs({"My Game - Part 2!.xbe", "007.xbe", "\xE9.xbe"}), "007.xbe=xbe007 My Game - Part 2!.xbe=my_game_part_2 \xC3\xA9.xbe=xbe "));
    // Two files of one name are told apart by their folders, and what is still the same by a number.
    CHECK(is(programs({"default.xbe", "update/default.xbe"}), "default.xbe=default update/default.xbe=update_default "));
    CHECK(is(programs({"a/b.xbe", "a_b.xbe", "c/b.xbe"}), "a/b.xbe=a_b a_b.xbe=a_b_2 c/b.xbe=c_b "));
}

TEST_MAIN_BEGIN
    RUN(names);
    RUN(identifiers);
TEST_MAIN_END
