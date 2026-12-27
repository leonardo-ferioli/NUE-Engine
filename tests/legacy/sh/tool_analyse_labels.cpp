// Where functions can be entered, and by whom they are found: labels after everything that can stop a processor, code that two functions share, loops that only wait, functions that use the memories inside the
// processor. The last case throws random bytes at the analysis: whatever it makes of them has to hold together (broken() in analyse_support.hpp, which every test of the analysis goes through).
#include "analyse_programs.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;
using Found = GuestFunction::Found;

TEST_CASE(a_tail_in_both) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(shared_tail(p, false));
        CHECK_CLEAN(l);
        // `two` is the last function before the tail and falls into it: it has it, and `one` has it again.
        CHECK_LIST(functions(l), from(b, {0x00, 0x08, 0x0C, 0x24}));
        const GuestFunction &one = l.need(b), &two = l.need(b + 0x0C);
        CHECK_LIST(blocks(one), from(b, {0x00, 0x08, 0x12, 0x1C}));
        CHECK_LIST(labels(one), from(b, {0x12, 0x16}));
        CHECK_LIST(blocks(two), from(b, {0x0C, 0x1C}));
        CHECK_LIST(labels(two), from(b, {0x12, 0x16}));          // 12 for `one`: a processor that comes back there is given to `two`
        CHECK_EQ(target_of(one, b + 0x12), b + 0x24);
        CHECK_EQ(target_of(two, b + 0x12), b + 0x24);
    }
}

TEST_CASE(a_tail_behind_a_third) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        const Looked l = look(shared_tail(p, true));
        CHECK_CLEAN(l);
        // The last function before the tail is `middle`, which does not have it: so the tail is a function of its own, and what it calls through r8 is still known.
        CHECK_LIST(functions(l), from(b, {0x00, 0x08, 0x10, 0x14, 0x28}));
        CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x08}));
        CHECK(l.need(b).labels.empty() && l.need(b + 0x08).labels.empty() && l.need(b + 0x10).labels.empty());
        const GuestFunction& tail = l.need(b + 0x14);
        CHECK(tail.found == Found::tail);
        CHECK_LIST(blocks(tail), from(b, {0x14, 0x1E}));
        CHECK_LIST(labels(tail), from(b, {0x18}));
        CHECK_EQ(target_of(tail, b + 0x14), b + 0x28);
        CHECK(l.need(b + 0x28).found == Found::call);
    }
}

TEST_CASE(a_loop_that_begins_before_its_function) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        const auto loop = a.bound();
        a.add(1, r0); a.nop();                                   // 00
        a.function("main");                                      // 04
        a.dt(r4); a.bf(loop); a.rts(); a.nop();
        const Looked l = look(a.program("before"));
        CHECK_CLEAN(l);
        CHECK_LIST(functions(l), from(b, {0x00, 0x04}));
        CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x04}));    // goes on in main
        CHECK_LIST(blocks(l.need(b + 0x04)), from(b, {0x04, 0x0C}));
        CHECK(l.need(b).labels.empty() && l.need(b + 0x04).labels.empty());
    }
}

TEST_CASE(what_stops_a_processor) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        Assembler a(b, p);
        a.function("main");
        a.op(Op::sleep);                                         // 00
        a.op(Op::trapa, 0, 0, 5);                                // 02
        a.op(Op::ldc_sr, 0, r0);                                 // 04
        a.op(Op::ldc_l_sr, 0, r15);                              // 06
        if (p == Profile::sh4) a.op(Op::pref, r1); else a.nop(); // 08
        a.nop();                                                 // 0A
        a.rts(); a.op(Op::ldc_sr, 0, r0);                        // 0C: in a slot it stops nowhere
        const Looked l = look(a.program("stops"));
        CHECK_CLEAN(l);
        const GuestFunction& main = l.need(b);
        if (p == Profile::sh4) CHECK_LIST(labels(main), from(b, {0x02, 0x04, 0x06, 0x08, 0x0A}));
        else CHECK_LIST(labels(main), from(b, {0x02, 0x04, 0x06, 0x08}));
        CHECK_EQ(main.inner, p == Profile::sh4);
    }
}

TEST_CASE(loops_that_wait) {
    for (Profile p : kBoth) {
        const bool sh4 = p == Profile::sh4;
        Assembler a(base_of(p), p);
        a.function("main");
        std::vector<uint32_t> idle;
        const uint32_t memory = sh4 ? 0x8C200000u : 0x06080000u, device = sh4 ? 0xA05F6900u : 0x25F80004u;

        a.literal(memory, r1);
        auto loop = a.bound();
        a.load(32, r1, r0); a.tst(r0, r0); idle.push_back(a.here()); a.bt(loop);          // a flag that an interrupt sets

        loop = a.bound();
        a.literal(memory + 0x10 + kUncached, r2); a.load(8, r2, r0); a.op(Op::extu_b, r0, r0); a.cmp_eq(3); idle.push_back(a.here()); a.bf_s(loop); a.mov(r0, r3);      // through the other view, and a slot that keeps the value

        loop = a.bound();
        a.load_disp(8, r4, r0); a.tst(1u); const uint32_t asks = a.here(); a.bt(loop);    // whose address the caller knows

        loop = a.bound();
        a.op(Op::mov_w_load_gbr, 0, 0, 6); a.tst(1u); const uint32_t global = a.here(); a.bt(loop);

        std::vector<uint32_t> busy;
        loop = a.bound(); a.dt(r5); busy.push_back(a.here()); a.bf(loop);                 // counts
        a.literal(device, r1);
        loop = a.bound(); a.load(32, r1, r0); a.tst(r0, r0); busy.push_back(a.here()); a.bt(loop);                 // a register that time alone changes
        loop = a.bound(); a.load(32, r6, r6); a.tst(r6, r6); busy.push_back(a.here()); a.bf(loop);                 // walks along a list
        loop = a.bound(); a.load(32, r7, r0); a.store(32, r0, r8); a.tst(r0, r0); busy.push_back(a.here()); a.bt(loop);            // stores
        a.literal(memory, r1);
        loop = a.bound(); a.load_inc(32, r1, r0); a.tst(r0, r0); busy.push_back(a.here()); a.bt(loop);             // goes on

        loop = a.bound(); idle.push_back(a.here()); a.bra(loop); a.nop();                 // for ever
        a.pool();
        const Looked l = look(a.program("waits"));
        CHECK_CLEAN(l);
        const GuestFunction& main = l.need(base_of(p));
        CHECK_LIST((std::vector<uint32_t>(main.idle.begin(), main.idle.end())), idle);
        CHECK_EQ(main.idle_if.size(), size_t(2));
        const auto at = main.idle_if.find(asks);
        CHECK(at != main.idle_if.end() && at->second.size() == 1 && at->second[0].reg == 4 && at->second[0].offset == 8);
        const auto by_gbr = main.idle_if.find(global);
        CHECK(by_gbr != main.idle_if.end() && by_gbr->second.size() == 1 && by_gbr->second[0].reg == 16 && by_gbr->second[0].offset == 12);
        for (uint32_t jump : busy) CHECK(!main.idle.count(jump) && !main.idle_if.count(jump));
    }
}

TEST_CASE(memories_inside_the_processor) {
    for (Profile p : kBoth) {
        const bool sh4 = p == Profile::sh4;
        Assembler a(base_of(p), p);
        const uint32_t queue = a.function("queue");
        if (sh4) a.literal(0xE0000000u, r1); else a.literal(0xC0000000u, r1);
        a.add(r4, r1); a.store(32, r5, r1); a.rts(); a.nop();
        const uint32_t cache = a.function("cache");
        a.literal(sh4 ? 0x7C001000u : 0xC0000800u, r1); a.store_disp(r5, 8, r1); a.rts(); a.nop();
        const uint32_t plain = a.function("plain");
        a.literal(0x7FFFFFFFu, r1); a.op(Op::and_, r4, r1); a.store(32, r4, r5); a.rts(); a.nop();       // a mask is no address
        a.pool();
        const Looked l = look(a.program("inner"));
        CHECK_CLEAN(l);
        CHECK(l.need(queue).inner);
        CHECK(l.need(cache).inner);
        CHECK(!l.need(plain).inner);
    }
}

TEST_CASE(whatever_the_bytes_are) {
    uint32_t state = 0x2545F491;
    const auto random = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
    unsigned found = 0;
    for (Profile p : kBoth) for (unsigned round = 0; round < 60; ++round) {
        Program program;
        program.profile = p;
        program.name = "random " + std::to_string(round);
        program.entry = base_of(p);
        ProgramSection s{"random", base_of(p), std::vector<uint8_t>(2048), true, true, {}};
        const auto put = [&](size_t at, uint16_t word) {
            s.bytes[at] = uint8_t(big_endian(p) ? word >> 8 : word);
            s.bytes[at + 1] = uint8_t(big_endian(p) ? word : word >> 8);
        };
        for (size_t at = 0; at < s.bytes.size(); at += 2) {
            uint16_t word = uint16_t(random());
            // Every second program has only instructions, and more jumps, calls, tables and literals than anybody writes.
            if (round & 1) {
                static constexpr Op often[] = {Op::bt, Op::bf_s, Op::bra, Op::bsr, Op::jsr, Op::jmp, Op::braf, Op::bsrf, Op::rts, Op::mov_l_pc, Op::mova, Op::mov_w_load_r0, Op::mov_l_load_r0, Op::cmp_hs, Op::add, Op::nop};
                if (random() % 3 == 0) word = uint16_t(isa::encode(often[random() % 16], random() % 16, random() % 16, random() % 256));
                while (!isa::decode(0, word, p).valid()) word = uint16_t(random());
            }
            put(at, word);
        }
        // Addresses among them, so that there is something to guess.
        for (unsigned k = 0; k < 24; ++k) {
            const size_t at = random() % 511 * 4;
            const uint32_t address = base_of(p) + random() % 1024 * 2;
            put(at, uint16_t(big_endian(p) ? address >> 16 : address));
            put(at + 2, uint16_t(big_endian(p) ? address : address >> 16));
        }
        program.sections.push_back(s);
        for (unsigned k = 0; k < 4; ++k) program.functions.push_back({"", 0, base_of(p) + random() % 1024 * 2, 0});
        found += unsigned(look(program).analysis.functions.size());
    }
    std::printf("  %u functions in 120 programs of noise\n", found);
    CHECK(found > 120);
}

TEST_MAIN_BEGIN
    RUN(a_tail_in_both);
    RUN(a_tail_behind_a_third);
    RUN(a_loop_that_begins_before_its_function);
    RUN(what_stops_a_processor);
    RUN(loops_that_wait);
    RUN(memories_inside_the_processor);
    RUN(whatever_the_bytes_are);
TEST_MAIN_END
