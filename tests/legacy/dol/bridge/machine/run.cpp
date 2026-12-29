// A recompiled program in the machine: what it stores and loads arrives where the console has it.
#include "guest.h"

#include "machine/fakes.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
ppc::Program g_program;

struct Game {
    std::unique_ptr<Guest> guest = make_guest(true);
    Game() {
        CHECK_EQ(ppc::place(guest->arena(), g_program), NUE_OK);
        guest->add_module(guest_module);
    }
    uint32_t at(const char* name) const {
        for (const ppc::FunctionSeed& f : g_program.functions) if (f.name == name) return f.address;
        std::printf("the guest has no function %s\n", name);
        std::exit(1);
    }
    template <class R = uint32_t, class... A> R call(const char* name, A... a) { return ppc::call750<R>(guest->context(), guest->base(), at(name), a...); }
};

TEST_CASE(both_views) {
    Game game;
    CHECK_EQ(game.call("views", 0x80020000u, 0xC0020000u), 0x11223322u);
    CHECK_EQ(get(*game.guest, 0x80020000), 0x11223322u);
    CHECK_EQ(game.call("views", 0x90020000u, 0xD0020000u), 0x11223322u);
    CHECK_EQ(get(*game.guest, 0x90020000), 0x11223322u);
}

TEST_CASE(widths) {
    using Access = FakeDevice::Access;
    for (const uint32_t base : {0x0C005000u, 0x0D006000u}) {
        Game game;
        FakeDevice d;
        d.values[0x0A] = 0x8001;
        d.values[0x40] = 0xFEDCBA98;
        game.guest->bus().attach(base, 0x100, d);
        CHECK_EQ(game.call("registers", base + 0xC0000000u), 0xFEDCBA98u);
        CHECK(d.log == (std::vector<Access>{{'r', 0x0A, 0x8001, 2}, {'w', 0x0C, 0x8801, 2}, {'w', 0x20, 0x01020304, 4}, {'w', 0x31, 0x7F, 1}, {'r', 0x40, 0xFEDCBA98, 4}}));
    }
}

TEST_CASE(stream) {
    std::vector<uint8_t> want = {0x98, 0, 3, 0x3F, 0xC0, 0, 0, 0x3F, 0xF8, 0, 0, 0, 0, 0, 0, 0x3F, 0xC0, 0, 0, 0x40, 0x20, 0, 0, 0x61};
    for (uint32_t n = 1; n <= 10; ++n) want.insert(want.end(), {uint8_t(n << 4), 0, 0, uint8_t(n)});
    for (const bool known : {true, false}) {
        Game game;
        FakePipe pipe;
        game.guest->set_pipe(&pipe);
        game.guest->context().f1.f64 = 1.5;
        game.guest->context().f1.ps1 = 2.5;
        if (known) game.call<void>("send", 0x80010000u);
        else game.call<void>("send_to", 0x80010000u, 0xCC008000u);
        CHECK(pipe.blocks == 2 && game.guest->context().pipe->count == 0);
        CHECK(pipe.bytes == want);
    }
}

TEST_CASE(line_of_the_locked_cache) {
    Game game;
    uint8_t* const base = game.guest->base();
    for (uint32_t n = 0; n < 0x200; ++n) base[0xE0000000 + n] = 0xEE;
    CHECK_EQ(game.call("locked", 0x00100000u, 0x12345678u), 0x12345678u);
    CHECK(base[0xE00000FF] == 0xEE && base[0xE0000100] == 0 && base[0xE000011F] == 0 && base[0xE0000120] == 0xEE);
    CHECK(get(*game.guest, 0x80100000) == 0 && get(*game.guest, 0x80100008) == 0x12345678 && get(*game.guest, 0x8010001C) == 0 && get(*game.guest, 0x80100020) == 0);
}

TEST_CASE(time_of_the_program) {
    Game game;                                                  // a stepped clock, 32 ticks for 64 branches
    game.call<void>("set_time", 3u, 0xFFFFFFF0u);
    const uint64_t first = game.call<uint64_t>("time"), second = game.call<uint64_t>("time");
    CHECK(first > 0x3FFFFFFF0 && first < 0x400000010 && second > first && second < first + 100);
    game.call<void>("set_time", 0u, 0u);
    const uint32_t turns = game.call("until", 100000u);
    CHECK(turns > 1000 && turns <= 100000);                     // its reading and its loops both move the clock
    CHECK(game.guest->clock().now() >= 100000);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string error;
    if (argc != 2 || !ppc::load(std::filesystem::path(argv[1]) / "program", g_program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    RUN(both_views);
    RUN(widths);
    RUN(stream);
    RUN(line_of_the_locked_cache);
    RUN(time_of_the_program);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
