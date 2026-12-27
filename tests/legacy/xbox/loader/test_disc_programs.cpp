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

TEST_CASE(names) {
    CHECK_STR(programs({"readme.txt", "xbe", ".xbe", "default.xbe.bak"}).c_str(), "");
    CHECK_STR(programs({"DEFAULT.XBE", "a.txt"}).c_str(), "DEFAULT.XBE=default ");
    CHECK_STR(programs({"a.xbe", "default.xbe", "Media/Game.xbe"}).c_str(), "default.xbe=default Media/Game.xbe=game a.xbe=a ");
    CHECK_STR(programs({"a.xbe", "default.xbe"}, "mine").c_str(), "default.xbe=mine_default a.xbe=mine_a ");
}

TEST_CASE(identifiers) {
    CHECK_STR(programs({"My Game - Part 2!.xbe", "007.xbe", "\xE9.xbe"}).c_str(), "007.xbe=xbe007 My Game - Part 2!.xbe=my_game_part_2 \xC3\xA9.xbe=xbe ");
    // Two files of one name are told apart by their folders, and what is still the same by a number.
    CHECK_STR(programs({"default.xbe", "update/default.xbe"}).c_str(), "default.xbe=default update/default.xbe=update_default ");
    CHECK_STR(programs({"a/b.xbe", "a_b.xbe", "c/b.xbe"}).c_str(), "a/b.xbe=a_b a_b.xbe=a_b_2 c/b.xbe=c_b ");
}

TEST_MAIN_BEGIN
    RUN(names);
    RUN(identifiers);
TEST_MAIN_END
