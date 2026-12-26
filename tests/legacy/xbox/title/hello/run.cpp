#include "guest.h"

#include "legacy/xbox/title/title.hpp"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    uint32_t reason = 0;
    xbox_test::Title t({.on_exit = [&](uint32_t r, const std::string&) { reason = r; }});
    if (!t.open(argv[1], guest_module)) return 1;
    *t.bridge.memory().ptr<uint32_t>(t.bridge.exports().address(156)) = 4242;   // KeTickCount
    CHECK_EQ(t.run(), 0);
    CHECK(t.said("hello 41 xbox"));
    CHECK_EQ(reason, 2u);
    CHECK_EQ(*t.bridge.memory().ptr<uint32_t>(0x80123450), 4242u);
    return xbox_test::result();
}
