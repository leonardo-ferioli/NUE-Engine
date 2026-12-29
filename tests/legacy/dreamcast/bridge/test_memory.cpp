// Where an access goes: main memory through every view, the processor's own addresses, devices, and nobody.
#include "bridge_support.hpp"

#include <algorithm>

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

TEST_CASE(every_view_of_one_word) {
    Console c;
    // P0 to P3 are views of the same 29 bits, and there main memory is repeated four times.
    unsigned views = 0;
    for (uint32_t view = 0; view < 0xE0000000u; view += 0x20000000u)
        for (uint32_t again = 0; again < 0x04000000u; again += kRamBytes) {
            const uint32_t address = view + 0x0C000000u + again + 0x123458u;
            const uint32_t value = 0xC0DE0000u + ++views;
            c.write(address, value, 4);
            CHECK_EQ(c.word(kRam + 0x123458), value);
            CHECK_EQ(c.read(address, 4), uint64_t(value));
            CHECK_EQ(c.bus().read(address, 4), uint64_t(value));
            CHECK(c.bus().memory(address, 4) == c.at(kRam + 0x123458));
        }
    CHECK_EQ(views, 28u);
    // Every size, little-endian.
    c.write(0xAC000100u, 0x44332211u, 4);
    CHECK_EQ(int(*c.at(kRam + 0x100)), 0x11);
    CHECK_EQ(c.read(0x0D000102u, 2), uint64_t(0x4433));
    CHECK_EQ(c.read(0x8E000103u, 1), uint64_t(0x44));
    c.write(0xAC000101u, 0xFFFFFFAAu, 1);
    c.write(0xAF000102u, 0xFFFFBBCCu, 2);
    CHECK_EQ(c.word(kRam + 0x100), 0xBBCCAA11u);
    c.bus().write(0x0C000100u, 0x5566u, 2);
    CHECK_EQ(c.word(kRam + 0x100), 0xBBCC5566u);
}

TEST_CASE(the_end_of_main_memory) {
    Console c;
    c.word(kRam + kRamBytes - 4, 0x44332211u);
    c.word(kRam, 0x88776655u);
    CHECK_EQ(c.read(0x0CFFFFFEu, 4), uint64_t(0x66554433));
    c.write(0xACFFFFFEu, 0xDDCCBBAAu, 4);
    CHECK_EQ(c.word(kRam + kRamBytes - 4), 0xBBAA2211u);
    CHECK_EQ(c.word(kRam), 0x8877DDCCu);
    // A transfer goes on at the beginning as well.
    std::vector<uint8_t> bytes(0x40), back(0x40);
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(i + 1);
    c.bus().write_block(0x0CFFFFE0u, bytes.data(), 0x40);
    CHECK_EQ(int(*c.at(kRam + kRamBytes - 1)), 0x20);
    CHECK_EQ(int(*c.at(kRam)), 0x21);
    CHECK_EQ(int(*c.at(kRam + 0x1F)), 0x40);
    c.bus().read_block(0x0DFFFFE0u, back.data(), 0x40);
    CHECK(back == bytes);
    CHECK(c.bus().memory(0x0CFFFFE0u, 0x20) == c.at(kRam + kRamBytes - 0x20));
    CHECK(c.bus().memory(0x0CFFFFE0u, 0x21) == nullptr);           // not in one piece
    CHECK(c.bus().memory(0x0C000000u, kRamBytes) == c.at(kRam));
    CHECK(c.bus().memory(0x0C000000u, kRamBytes + 1) == nullptr);
    CHECK(c.bus().memory(0x04000000u, 4) == nullptr);
    CHECK(c.bus().memory(0xEC000000u, 4) == nullptr);              // the processor's own addresses are no view of it
}

TEST_CASE(devices) {
    Console c;
    Registers holly, late, chip;
    c->devices().add(0x005F6800, 0x1500, holly, "Holly");
    c->devices().add(0x005F7000, 0x100, late, "drive");
    c->onchip().add(0xFF000000u, 0x01000000, chip, "chip");
    CHECK_EQ(c.read(0xA05F6900u, 4), Registers::value_at(0x005F6900, 4));
    c.write(0x805F6904u, 0x12345678u, 2);
    c.bus().write(0x005F6908, 7, 4);
    CHECK_EQ(holly.accesses.size(), size_t(3));
    CHECK((holly.accesses[0] == Registers::Access{0x005F6900, Registers::value_at(0x005F6900, 4), 4, false}));
    CHECK_EQ(holly.accesses[1].address, 0x005F6904u);              // the physical address
    CHECK_EQ(holly.accesses[1].bytes, 2u);
    CHECK(holly.accesses[1].write && holly.accesses[2].write);
    c.read(0xA05F7080u, 1);
    CHECK_EQ(late.accesses.size(), size_t(1));                     // the range that was added last
    c.write(0xFF000038u, 0x10, 4);                                 // a register on the chip: the address that the program uses
    CHECK_EQ(c.bus().read(0xFFD80008u, 4), Registers::value_at(0xFFD80008u, 4));
    CHECK_EQ(chip.accesses.size(), size_t(2));
    CHECK_EQ(chip.accesses[0].address, 0xFF000038u);
}

// Eight bytes, a pair of floating point registers: two accesses, and the first register, which comes in the high half, is at the lower address.
TEST_CASE(pairs_of_registers) {
    Console c;
    Registers r;
    c->devices().add(0x005F8000, 0x2000, r, "registers");
    const uint64_t pair = 0x1111111122222222ull;
    c.write(0xAC000200u, pair, 8);
    CHECK_EQ(c.word(kRam + 0x200), 0x11111111u);
    CHECK_EQ(c.word(kRam + 0x204), 0x22222222u);
    CHECK_EQ(c.read(0x0C000200u, 8), pair);
    c.write(0xA05F8040u, pair, 8);
    CHECK_EQ(r.accesses.size(), size_t(2));
    CHECK((r.accesses[0] == Registers::Access{0x005F8040, 0x11111111, 4, true}));
    CHECK((r.accesses[1] == Registers::Access{0x005F8044, 0x22222222, 4, true}));
    r.accesses.clear();
    CHECK_EQ(c.read(0xA05F8040u, 8), Registers::value_at(0x005F8040, 4) << 32 | Registers::value_at(0x005F8044, 4));
    CHECK_EQ(r.accesses.size(), size_t(2));
    CHECK_EQ(r.accesses[0].address, 0x005F8040u);
    c.write(0xE0000020u, pair, 8);                                 // a store queue
    CHECK_EQ(c.ctx().sq[8], 0x11111111u);
    CHECK_EQ(c.ctx().sq[9], 0x22222222u);
    CHECK_EQ(c.read(0xE0000020u, 8), pair);
}

// Generated code that uses the cache as memory: *(r4) = r5, and back from r6.
SH_FUNC(sub_8C011000) {
    SH_ENTER(0x8C011000)
    SH_INNER_STORE_U32(ctx.r[4], ctx.r[5]);
    ctx.r[0] = SH_INNER_LOAD_U32(ctx.r[6]);
    { const uint32_t target = ctx.pr; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

TEST_CASE(the_cache_as_memory) {
    Console c;
    constexpr uint32_t kOn = 1u << 0, kAsMemory = 1u << 5, kByBit25 = 1u << 7;                    // CCR: OCE, ORA, OIX
    c->functions().set(0x8C011000, sub_8C011000);
    // The bank is address bit 13.
    c->cache_control(kOn | kAsMemory);
    c.write(0x7C000010u, 0x11111111u, 4);
    c.write(0x7C002010u, 0x22222222u, 4);
    CHECK_EQ(c.read(0x7C000010u, 4), uint64_t(0x11111111));
    CHECK_EQ(c.read(0x7C002010u, 4), uint64_t(0x22222222));
    CHECK_EQ(c.read(0x7C001010u, 4), uint64_t(0x11111111));        // bit 12 does not count: each bank is there twice
    CHECK_EQ(c.read(0x7FFFE012u, 2), uint64_t(0x2222));
    CHECK_EQ((c->call<Env, uint32_t>(0x8C011000, 0x7C000018u, 0x33333333u, 0x7C003010u)), 0x22222222u);
    CHECK_EQ(c.read(0x7C004018u, 4), uint64_t(0x33333333));        // generated code and the bridge mean the same place
    c.write(0x7C000020u, 0x1111111122222222ull, 8);
    CHECK_EQ(c.read(0x7C000024u, 4), uint64_t(0x22222222));
    // The bank is address bit 25. The same 8 KiB.
    c->cache_control(kOn | kAsMemory | kByBit25);
    CHECK_EQ(c.read(0x7C000010u, 4), uint64_t(0x11111111));
    CHECK_EQ(c.read(0x7C002010u, 4), uint64_t(0x11111111));
    CHECK_EQ(c.read(0x7E000010u, 4), uint64_t(0x22222222));
    CHECK_EQ((c->call<Env, uint32_t>(0x8C011000, 0x7E001FFCu, 0x44444444u, 0x7E000010u)), 0x22222222u);
    c->cache_control(kOn | kAsMemory);
    CHECK_EQ(c.read(0x7C002FFCu, 4), uint64_t(0x44444444));
    // Otherwise nobody is there: reads give 0 and writes are lost.
    for (const uint32_t ccr : {0u, kOn, kAsMemory, kOn | kByBit25}) {
        c->cache_control(ccr);
        c.write(0x7C000010u, 0x55555555u, 4);
        CHECK_EQ(c.read(0x7C000010u, 4), uint64_t(0));
        CHECK_EQ((c->call<Env, uint32_t>(0x8C011000, 0x7C000010u, 0x55555555u, 0x7C000010u)), 0u);
    }
    c->cache_control(kOn | kAsMemory);
    CHECK_EQ(c.read(0x7C000010u, 4), uint64_t(0x11111111));
}

TEST_CASE(the_arrays_of_the_caches) {
    Console c;
    Log log;
    // A program that empties the operand cache line by line looks whether a line is dirty and writes 0 to it: nothing is dirty here.
    for (uint32_t line = 0; line < 512; ++line) {
        CHECK_EQ(c.read(0xF4000008u + 32 * line, 4), uint64_t(0));
        c.write(0xF4000008u + 32 * line, 0, 4);
    }
    CHECK_EQ(c.read(0xF0000000u, 4), uint64_t(0));
    CHECK(log.lines.empty());
    c.write(0xF6000000u, 0x8C000100u, 4);                          // the address translation: said once
    c.write(0xF6000100u, 0x8C000100u, 4);
    CHECK_EQ(log.count("MMU"), 1u);
}

TEST_CASE(nobody_is_there) {
    Console c;
    Log log;
    c.ctx().pr = 0x8C0123A4u;
    CHECK_EQ(c.read(0xA05F9000u, 4), uint64_t(0));
    CHECK_EQ(log.count("the program reads 005F9000, the PowerVR2"), 1u);
    CHECK_EQ(log.count("pr 8C0123A4"), 1u);
    c.read(0x805F9000u, 2);                                        // the same place
    CHECK_EQ(log.lines.size(), size_t(1));
    c.write(0xA05F9000u, 0xABCD, 4);                               // a write is another matter
    c.write(0xA05F9000u, 0xABCE, 4);
    CHECK_EQ(log.lines.size(), size_t(2));
    CHECK_EQ(log.count("writes ABCD to 005F9000"), 1u);
    c.write(0xFF000010u, 1, 4);
    CHECK_EQ(log.count("the devices on the processor's chip"), 1u);
    c.read(0xA0000014u, 4);
    CHECK_EQ(log.count("reads 00000014, the boot ROM"), 1u);
    std::vector<uint8_t> block(64, 0xFF);
    c.bus().read_block(0x00800000, block.data(), 64);
    CHECK_EQ(log.count("a transfer reads 00800000, the sound memory"), 1u);
    CHECK_EQ(std::count(block.begin(), block.end(), 0), 64);
    CHECK_EQ(log.lines.size(), size_t(5));
    // What a module has of the boot ROM is worth a line too: a program that reads there expects a ROM.
    Registers rom;
    c->devices().add(0, 0x200000, rom, "ROM");
    c.read(0xA0000100u, 2);
    c.read(0xA0000100u, 2);
    CHECK_EQ(log.count("the program reads the boot ROM at 00000100"), 1u);
    CHECK_EQ(log.lines.size(), size_t(6));
}

TEST_CASE(too_many_to_write_down) {
    Console c;
    Log log;
    c->set_report_limit(3);
    for (uint32_t i = 0; i < 10; ++i) c.read(0xA1000000u + 4 * i, 4);
    CHECK_EQ(log.lines.size(), size_t(3));
    CHECK_EQ(log.count("too many"), 1u);
}

// What the host puts in the arena is nowhere on the console, and the program reaches it.
TEST_CASE(memory_of_the_host) {
    Console c;
    Log log;
    const uint32_t block = c->arena().alloc(256);
    CHECK(block >= 0xE4000000u && block < 0xF0000000u);
    c.write(block + 8, 0x01020304, 4);
    CHECK_EQ(int(c.at(block)[8]), 4);
    CHECK_EQ(c.read(block + 10, 1), uint64_t(2));
    CHECK(log.lines.empty());
    c->arena().free(block);
}

TEST_MAIN_BEGIN
RUN(every_view_of_one_word);
RUN(the_end_of_main_memory);
RUN(devices);
RUN(pairs_of_registers);
RUN(the_cache_as_memory);
RUN(the_arrays_of_the_caches);
RUN(nobody_is_there);
RUN(too_many_to_write_down);
RUN(memory_of_the_host);
TEST_MAIN_END
