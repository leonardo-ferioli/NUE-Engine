// Which code is in memory: programs that take each other's place, the signs by which that is found out, and calls to where there is none.
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

// Programs for the same place: int which(). The bytes in memory are only looked at, so any will do.
SH_FUNC(program_one) { SH_ENTER(0x8C100000) ctx.r[0] = 1u; { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) } SH_RESUME_BEGIN SH_RESUME_END }
SH_FUNC(program_two) { SH_ENTER(0x8C100000) ctx.r[0] = 2u; { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) } SH_RESUME_BEGIN SH_RESUME_END }
SH_FUNC(program_three) {                                           // begins with the same bytes as the second
    SH_ENTER(0x8C100000)
    ctx.cycles += 1u;
    SH_CHECKPOINT(0x8C100004, 0)
loc_8C100004:
    ctx.r[0] = 3u;
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C100004) SH_RESUME_END
}

constexpr uint32_t kPlace = 0x8C100000, kSize = 256;
struct Bytes {
    uint8_t one[kSize], two[kSize], three[kSize];
    Bytes() {
        for (uint32_t i = 0; i < kSize; ++i) { one[i] = uint8_t(i); two[i] = uint8_t(0xFF - i); three[i] = i < 128 ? two[i] : uint8_t(i ^ 0x55); }
    }
};
static const Bytes g_bytes;
static const CodeEntry kOne[] = {{0, 0x10, program_one}}, kTwo[] = {{0, 0x10, program_two}}, kThree[] = {{0, 0x10, program_three}};
static const CodeRange kCode[] = {{0, 100}, {104, kSize - 104}};   // bytes 100 to 103 are the program's data
static CodeSection section(const char* name, const uint8_t* bytes, const CodeEntry* entry) {
    return {name, kPlace, kSize, kCode, 2, code_hash(bytes, kSize, kCode, 2), code_hash(bytes, kSize, kCode, 2, kHeadBytes), entry, 1, false};
}
static const CodeSection kSections[] = {section("one", g_bytes.one, kOne), section("two", g_bytes.two, kTwo), section("three", g_bytes.three, kThree)};
static const CodeModule kPrograms = {kCodeModuleVersion, Profile::sh4, "programs", 0, kSections, 3};

struct Overlays : Console {
    Overlays() {
        unit->add_code(kPrograms);
        add(kTurnsProgram);
    }
    void put(const uint8_t* bytes) { std::memcpy(at(kPlace), bytes, kSize); }
    uint32_t which() { return unit->call<Env, uint32_t>(kPlace); }
    void cache(uint32_t address, CacheOp op) { static_cast<nue::legacy::sh::Host&>(*unit).cache(ctx(), address, op); }
    void everything_changed() { bus().wrote_code(0x0C000000, kRamBytes); }                         // what dreamcast/system says when CCR.ICI is written
};

TEST_CASE(a_transfer_brings_a_program) {
    Overlays c;
    // From the disc: the transfer has a physical address, and says when it is done.
    c.bus().write_block(0x0C100000, g_bytes.one, kSize);
    c.bus().wrote_code(0x0C100000, kSize);
    CHECK(c->functions().find(kPlace) == program_one);
    CHECK_EQ(c.which(), 1u);
    c.bus().write_block(0xAC100000u, g_bytes.two, kSize);
    c.bus().wrote_code(0xAC100000u, kSize);
    CHECK_EQ(c.which(), 2u);
    // The program changes its own data: it is the same program, and it stays registered.
    c.word(kPlace + 100, 0x12345678u);
    c.bus().wrote_code(0x0C100000, kSize);
    CHECK_EQ(c.which(), 2u);
    CHECK(c->functions().holds(kSections[1]));
    // Bytes that are no program: it is gone.
    c.word(kPlace + 32, 0);
    c.bus().wrote_code(0x0C100020, 4);
    CHECK(c->functions().find(kPlace) == nullptr);
    // A range that goes past the end of the memory, and one that is no memory.
    c.put(g_bytes.one);
    c.bus().wrote_code(0x0CFFFF00, 0x100200);
    CHECK_EQ(c.which(), 1u);
    c.bus().wrote_code(0x04000000, 0x100);
    CHECK_EQ(c.which(), 1u);
}

// The program's own copy, and then only a call: nothing is registered there, so the bytes are looked at.
TEST_CASE(a_call_finds_a_program) {
    Overlays c;
    c.put(g_bytes.two);
    CHECK_EQ(c.which(), 2u);
    CHECK(c->functions().holds(kSections[1]));
}

TEST_CASE(an_emptied_cache) {
    Overlays c;
    c->set_look_interval(10000);
    c.put(g_bytes.one);
    c.everything_changed();                                        // the first time all of memory is looked at
    CHECK(c->functions().find(kPlace) == program_one);
    // Soon after it only what is registered, and of that the first bytes: another program is seen at once.
    CHECK(c->run_until(100));
    c.put(g_bytes.two);
    CHECK_EQ(c.which(), 1u);                                       // without a sign nobody looks
    c.everything_changed();
    CHECK(c->functions().find(kPlace) == program_two);
    // One that begins alike is not, until the time is over.
    c.put(g_bytes.three);
    c.everything_changed();
    CHECK(c->functions().find(kPlace) == program_two);
    CHECK(c->run_until(9000));
    CHECK(c->functions().find(kPlace) == program_two);
    CHECK(c->run_until(11000));
    CHECK(c->functions().find(kPlace) == program_three);
    // A look is owed once, and not again and again.
    c.put(g_bytes.two);
    CHECK(c->run_until(50000));
    CHECK(c->functions().find(kPlace) == program_three);
}

// Lines that the program wrote back from the operand cache before it emptied the other one: these are looked at whatever the time.
TEST_CASE(lines_that_were_written_back) {
    Overlays c;
    c.put(g_bytes.two);
    c.everything_changed();
    c.put(g_bytes.three);
    for (uint32_t line = 0; line < kSize; line += 32) c.cache(kPlace + line, CacheOp::write_back);
    CHECK(c->functions().find(kPlace) == program_two);             // alone they say nothing: data goes to memory like that too
    c.everything_changed();
    CHECK(c->functions().find(kPlace) == program_three);
    c.put(g_bytes.two);
    c.cache(0x0C100080u, CacheOp::invalidate);                     // thrown away, not written
    c.cache(0xE0000000u, CacheOp::purge);
    c.everything_changed();
    CHECK(c->functions().find(kPlace) == program_three);
    c.cache(0x0C1000A0u, CacheOp::purge);
    c.everything_changed();
    CHECK(c->functions().find(kPlace) == program_two);
}

// The way of a program that makes the processor forget one line after the other, through the address table of the instruction cache.
TEST_CASE(line_by_line) {
    Overlays c;
    c.put(g_bytes.two);
    c.everything_changed();
    CHECK_EQ(c.which(), 2u);
    c.put(g_bytes.three);
    for (uint32_t v = kPlace; v < kPlace + kSize; v += 32) c.write(0xF0000000u | (v & 0x1FE0u), v & 0xFFFFFC00u, 4);
    CHECK_EQ(c.which(), 3u);
    // The table emptied by the number of the line alone.
    c.put(g_bytes.one);
    for (uint32_t line = 0; line < 256; ++line) c.write(0xF0000000u + 32 * line, 0, 4);
    CHECK_EQ(c.which(), 1u);
}

// What is in memory from the start is not looked at.
TEST_CASE(resident) {
    Overlays c;
    c.everything_changed();
    c.write(0xF0000000u, 0x8C010000u, 4);
    c.bus().wrote_code(0x0C010000, 0x100);
    CHECK(c->functions().find(kProgram) == sub_8C010000);
}

TEST_CASE(nowhere) {
    Overlays c;
    c.ctx().pr = 0x8C0100AAu;
    const auto go = [&](uint32_t address) {
        c->start(address);
        c.ctx().pr = 0x8C0100AAu;
        return fatal_text([&] { c->run_until(c->now() + 1000); });
    };
    std::string text = go(0x8C300000u);
    CHECK(holds(text, "went to 8C300000 (pr 8C0100AA)"));
    CHECK(holds(text, "none of the 3 sections"));
    text = go(kPlace + 0x40);                                      // memory holds zeros
    CHECK(holds(text, "went to 8C100040 (pr 8C0100AA), 40 bytes into where section one would be"));
    c.put(g_bytes.two);
    c.bus().wrote_code(0x0C100000, kSize);
    text = go(kPlace + 0x40);
    CHECK(holds(text, "40 bytes into section two"));
    CHECK(holds(text, "seeds"));
}

// A place in the middle of a function that can be entered there: a return address that the program took from somewhere.
TEST_CASE(a_label_inside_a_function) {
    Overlays c;
    c.put(g_bytes.three);
    CHECK_EQ((c->call<Env, uint32_t>(kPlace + 4)), 3u);
    CHECK_EQ((c->call<Env, uint32_t>(0xAC100004u)), 3u);           // past the cache
}

// The port has an answer to calls to nowhere: here a function that is called instead.
static bool answers(void* user, Context& ctx, uint8_t*, uint32_t address) {
    ++*static_cast<unsigned*>(user);
    if (address != 0x8C400000u) return false;
    ctx.r[0] = 77;
    ctx.pc = ctx.pr;
    return true;
}
TEST_CASE(the_port_answers) {
    Overlays c;
    unsigned asked = 0;
    c->set_missing(answers, &asked);
    CHECK_EQ((c->call<Env, uint32_t>(0x8C400000u)), 77u);
    c->start(0x8C400010u);
    CHECK(holds(fatal_text([&] { c->run_until(1000); }), "8C400010"));
    CHECK_EQ(asked, 2u);
    c.put(g_bytes.one);
    CHECK_EQ(c.which(), 1u);
    CHECK_EQ(asked, 2u);                                           // after the machine's own ways
}

TEST_CASE(code_of_another_kind) {
    Console c;
    CodeModule module = kPrograms;
    module.version = kCodeModuleVersion + 1;
    CHECK(holds(fatal_text([&] { c->add_code(module); }), "translate it again"));
    module = kPrograms;
    module.profile = Profile::sh2;
    CHECK(holds(fatal_text([&] { c->add_code(module); }), "another processor (sh2)"));
}

TEST_MAIN_BEGIN
RUN(a_transfer_brings_a_program);
RUN(a_call_finds_a_program);
RUN(an_emptied_cache);
RUN(lines_that_were_written_back);
RUN(line_by_line);
RUN(resident);
RUN(nowhere);
RUN(a_label_inside_a_function);
RUN(the_port_answers);
RUN(code_of_another_kind);
TEST_MAIN_END
