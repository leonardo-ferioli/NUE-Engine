// The comparison of a translated program with the interpreter: it says nothing when they agree, and finds a mistake that was put into a function written by hand, whatever it does wrong: a result, the time, a byte in
// memory, or something that only happens when the code is not cut. What is not a mistake of the translation is told apart.
#include "asm/assembler.hpp"
#include "nue_test.h"
#include "trace_support.hpp"

#include "nue_legacy/sm83/compare.hpp"
#include "nue_legacy/sm83/recomp.h"

#include "sm83_ram_generated_again.h"
#include "sm83_ram_over_again.h"
#include "sm83_ram_patch.h"
#include "sm83_ram_places_again.h"

using namespace nue::legacy::sm83::test;

class Machine : public ComparedMachine {
public:
    explicit Machine(const std::vector<uint8_t>& rom, bool direct = false) : cartridge(rom, direct) {}
    Context& context() override { return cartridge.c; }
    std::string difference(ComparedMachine& other) override { return noise == static_cast<Machine&>(other).noise ? "" : "noise"; }
    // From outside: no time passes.
    void put(uint16_t address, uint8_t value) { cartridge.c.bus.write(cartridge.c, address, value); }
    Cartridge cartridge;
    unsigned noise = 0;
};

// Reads the button of the frame, and lets a routine in bank 1 make something of it.
static const char* const kProgram = R"(
@0:0100
LD SP,DFFE
LD HL,C100
loop:
LDH A,(00)
LD B,A
CALL 4000
LD (C100),A
JR loop
@1:4000
LD A,B
ADD A,11
LD (C200),A
RET
)";

enum class Mistake { none, result, time, memory, uncut };
static Mistake mistake;
static bool wrong(const Context& c, Mistake m) { return mistake == m && c.b == 7; }
static void routine(Context& c) {
    switch (c.pc) { case 0x4000: goto E_4000; case 0x4001: goto E_4001; case 0x4003: goto E_4003; case 0x4006: goto E_4006; default: step(c); return; }
E_4000: { tick(c, 1); c.a = c.b; }
    SM83_BOUNDARY(0x4001)
    if (wrong(c, Mistake::uncut)) c.b = 8;                         // on the way from one instruction to the next
E_4001: { tick(c, wrong(c, Mistake::time) ? 3 : 2); ops::add(c, wrong(c, Mistake::result) ? 0x12 : 0x11); }
    SM83_BOUNDARY(0x4003)
E_4003: { tick(c, 3); write(c, 0xC200, uint8_t(c.a + (wrong(c, Mistake::memory) ? 1 : 0))); }
    SM83_BOUNDARY(0x4006)
E_4006: { tick(c, 1); const uint16_t to = ops::pop(c); tick(c, 1); SM83_LEAVE(to) }
}

struct ByHand {
    std::vector<uint8_t> rom = make_rom(kProgram, 4);
    uint16_t page[256] = {};
    const uint16_t* view[64] = {};
    const uint16_t* const* views[2 * kBanks] = {};
    Function* functions[2] = {nullptr, routine};
    Program program;
    ByHand() {
        page[0] = page[1] = page[3] = page[6] = 1;
        view[0] = page;
        views[kBanks + 1] = view;
        program = {kProgramVersion, uint32_t(sizeof(Context)), {uint32_t(rom.size()), rom_hash(rom.data(), rom.size())}, views, functions, nullptr, 0};
    }
    ByHand(const ByHand&) = delete;
    ByHand& operator=(const ByHand&) = delete;
};

// The button of frame n is n.
static CompareOptions options(const ByHand& by_hand) {
    CompareOptions o;
    o.program = &by_hand.program;
    o.make = [&by_hand] { return std::make_unique<Machine>(by_hand.rom); };
    o.input = [](ComparedMachine& m, uint64_t frame) { static_cast<Machine&>(m).put(0xFF00, uint8_t(frame)); };
    o.frames = 12;
    o.ticks = 100 * 8;
    return o;
}

TEST_CASE(they_agree) {
    const ByHand by_hand;
    mistake = Mistake::none;
    const Difference d = compare(options(by_hand));
    CHECK(d.kind == Difference::Kind::none);
    CHECK_EQ(d.frame, uint64_t(12));
    CHECK_STR(d.message().c_str(), "12 frames, no difference");

    const struct { const Program* program; const char* source; } guests[] = {
        {&sm83_ram_patch_program, kMemoryGuests[0].source},
        {&sm83_ram_over_again_program, kMemoryGuests[1].source},
        {&sm83_ram_generated_again_program, kMemoryGuests[4].source},
        {&sm83_ram_places_again_program, kMemoryGuests[5].source},
    };
    for (const auto& g : guests) for (const bool direct : {false, true}) {
        const std::vector<uint8_t> rom = make_rom(g.source, 4);
        CompareOptions o;
        o.program = g.program;
        o.make = [&] { return std::make_unique<Machine>(rom, direct); };
        o.frames = 30;
        o.ticks = 37 * 8;
        const Difference none = compare(o);
        CHECK(none.kind == Difference::Kind::none);
        if (none.kind != Difference::Kind::none) std::printf("  %s\n", none.message().c_str());
    }
}

static Difference found(Mistake m) {
    const ByHand by_hand;
    mistake = m;
    const Difference d = compare(options(by_hand));
    std::printf("  %s\n", d.message().c_str());
    CHECK_EQ(d.frame, uint64_t(7));
    CHECK(d.now >= 700 * 8 && d.now < 800 * 8);
    CHECK(!d.in_memory && d.bank == 1);
    return d;
}

TEST_CASE(a_wrong_result) {
    const Difference d = found(Mistake::result);
    CHECK(d.kind == Difference::Kind::instruction);
    CHECK_EQ(int(d.address), 0x4001);
    CHECK_STR(d.text.c_str(), "ADD A,11");
    CHECK(d.field == "a" && d.translated == "19" && d.interpreted == "18");
    CHECK(d.message().find(", 01:4001 ADD A,11: a is 19, and 18 when it is interpreted") != std::string::npos);
}
TEST_CASE(a_wrong_time) {
    const Difference d = found(Mistake::time);
    CHECK(d.kind == Difference::Kind::instruction);
    CHECK_EQ(int(d.address), 0x4001);
    CHECK(d.field == "now" && d.translated == std::to_string(d.now + 24));
}
TEST_CASE(a_wrong_byte) {
    const Difference d = found(Mistake::memory);
    CHECK(d.kind == Difference::Kind::instruction);
    CHECK_EQ(int(d.address), 0x4003);
    CHECK_STR(d.text.c_str(), "LD (C200),A");
    CHECK(d.field == "memory C200" && d.translated == "19" && d.interpreted == "18");
}
// One instruction at a time everything is right.
TEST_CASE(only_in_one_piece) {
    const Difference d = found(Mistake::uncut);
    CHECK(d.kind == Difference::Kind::uncut);
    CHECK_EQ(int(d.address), 0x4001);
    CHECK(d.field == "a" && d.translated == "19" && d.interpreted == "18");
    CHECK(d.message().find("not when it runs one instruction at a time") != std::string::npos);
}

// Code in memory is told by its address alone.
TEST_CASE(in_memory) {
    const std::vector<uint8_t> rom = make_rom("@0:0100\nLD SP,DFFE\nLD A,1C\nLD (C000),A\nLD A,C9\nLD (C001),A\nloop:\nCALL C000\nJR loop\n", 4);
    static const uint8_t bytes[] = {0x1C, 0xC9}, mask[] = {0xFF, 0xFF};
    static const RamBlock blocks[] = {{0xC000, 2, bytes, mask, 0, [](Context& c) {                          // INC E, and nothing after 5
        if (c.pc == 0xC000) { tick(c, 1); c.e = c.e == 5 ? uint8_t(5) : uint8_t(c.e + 1); c.f = uint8_t((c.f & kC) | (c.e & 15 ? 0 : kH) | (c.e ? 0 : kZ)); SM83_LEAVE(0xC001) }
        tick(c, 1);
        const uint16_t to = ops::pop(c);
        tick(c, 1);
        c.pc = to;
    }}};
    static Function* const functions[] = {nullptr};
    static const uint16_t* const* const views[2 * kBanks] = {};
    const Program program = {kProgramVersion, uint32_t(sizeof(Context)), {uint32_t(rom.size()), 0}, views, functions, blocks, 1};
    CompareOptions o;
    o.program = &program;
    o.make = [&] { return std::make_unique<Machine>(rom); };
    o.ticks = 1000;
    const Difference d = compare(o);
    CHECK(d.kind == Difference::Kind::instruction && d.in_memory);
    CHECK_EQ(int(d.address), 0xC000);
    CHECK(d.field == "e" && d.translated == "05" && d.interpreted == "06");
    CHECK(d.message().find(", ram C000 INC E: e is 05") != std::string::npos);
}

TEST_CASE(no_mistake_of_the_translation) {
    const ByHand by_hand;
    mistake = Mistake::none;
    // Two machines that are not the same from the beginning.
    CompareOptions o = options(by_hand);
    unsigned made = 0;
    o.make = [&] { auto m = std::make_unique<Machine>(by_hand.rom); m->put(0xC345, uint8_t(made++)); return m; };
    Difference d = compare(o);
    CHECK(d.kind == Difference::Kind::start && d.field == "memory C345");

    // Something that comes from outside, once.
    o = options(by_hand);
    bool once = true;
    o.input = [&](ComparedMachine& m, uint64_t frame) {
        static_cast<Machine&>(m).put(0xFF00, uint8_t(frame));
        if (frame == 3 && once) { static_cast<Machine&>(m).put(0xC345, 1); once = false; }
    };
    d = compare(o);
    CHECK(d.kind == Difference::Kind::unsteady && d.frame == 3 && d.field == "memory C345");

    // What only the console knows.
    o = options(by_hand);
    o.input = [](ComparedMachine& m, uint64_t frame) { static_cast<Machine&>(m).noise = frame == 2 && m.context().program ? 1 : 0; };
    d = compare(o);
    CHECK(d.kind == Difference::Kind::instruction && d.frame == 2 && d.field == "noise" && d.translated.empty());
}

TEST_MAIN_BEGIN
RUN(they_agree);
RUN(a_wrong_result);
RUN(a_wrong_time);
RUN(a_wrong_byte);
RUN(only_in_one_piece);
RUN(in_memory);
RUN(no_mistake_of_the_translation);
TEST_MAIN_END
