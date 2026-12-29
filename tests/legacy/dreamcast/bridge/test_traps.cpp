// `trapa`: the guest's own handler, which reads what happened from the processor's registers, and the port that answers first.
#include "bridge_code.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

// The registers of the processor's chip that the bridge writes: TRA and EXPEVT.
class Chip final : public nue::legacy::machine::Device {
public:
    uint32_t tra = 0xFFFFFFFFu, expevt = 0;
    unsigned others = 0;
    uint64_t read(uint32_t address, unsigned) override { return address == 0xFF000020u ? tra : address == 0xFF000024u ? expevt : 0; }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        if (address == 0xFF000020u && bytes == 4) tra = uint32_t(value);
        else if (address == 0xFF000024u && bytes == 4) expevt = uint32_t(value);
        else ++others;
    }
};

// r0 = 5; trapa #42; return r0 + 1000 * r8
SH_FUNC(sub_8C012500) {
    SH_ENTER(0x8C012500)
    ctx.r[0] = 5u;
    ctx.r[8] = 0u;
    ctx.cycles += 3u;
    SH_TRAPA(0x8C012504, 42u, 0x8C012506)
loc_8C012506:
    ctx.r[0] += ctx.r[8] * 1000u;
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C012506) SH_RESUME_END
}
// The handler at VBR + 0x100: keeps EXPEVT and TRA, counts, and gives r8 back. Its r0 is the other bank's.
SH_FUNC(general_handler) {
    SH_ENTER(0x8C00F500)
    ctx.r[0] = SH_LOAD_U32(0xFF000024u);
    SH_STORE_U32(kSeen, ctx.r[0]);
    ctx.r[0] = SH_LOAD_U32(0xFF000020u);
    SH_STORE_U32(kSeen + 4u, ctx.r[0]);
    SH_STORE_U32(kSeen + 8u, ctx.spc);
    SH_STORE_U32(kSeen + 12u, SH_READ_SR());
    ctx.r[8] = 9u;
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

TEST_CASE(the_handler_of_the_guest) {
    Console c;
    Chip chip;
    c->onchip().add(0xFF000000u, 0x01000000, chip, "chip");
    c->functions().set(0x8C012500, sub_8C012500);
    c->functions().set(kGeneralVector, general_handler);
    c.open(3);
    CHECK_EQ((c->call<Env, uint32_t>(0x8C012500)), 9005u);
    CHECK_EQ(chip.tra, 42u * 4);
    CHECK_EQ(chip.expevt, 0x160u);
    CHECK_EQ(chip.others, 0u);
    CHECK_EQ(c.word(kSeen), 0x160u);                               // written before the handler began
    CHECK_EQ(c.word(kSeen + 4), 42u * 4);
    CHECK_EQ(c.word(kSeen + 8), 0x8C012506u);
    CHECK_EQ(c.word(kSeen + 12), kSrMd | kSrRb | kSrBl | 3u << 4); // blocked, and the mask as it was
    CHECK_EQ(ops::status::read_sr(c.ctx()), kSrMd | 3u << 4);
}

static bool port(void* user, Context& ctx, uint8_t*, uint32_t number) {
    if (number != *static_cast<uint32_t*>(user)) return false;
    ctx.r[8] = 4;
    return true;
}
TEST_CASE(the_port_answers) {
    Console c;
    Chip chip;
    c->onchip().add(0xFF000000u, 0x01000000, chip, "chip");
    c->functions().set(0x8C012500, sub_8C012500);
    c->functions().set(kGeneralVector, general_handler);
    c.open();
    uint32_t number = 42;
    c->set_trap(port, &number);
    CHECK_EQ((c->call<Env, uint32_t>(0x8C012500)), 4005u);
    CHECK_EQ(chip.tra, 0xFFFFFFFFu);                               // nothing happened to the processor
    number = 41;                                                   // not this one: the guest's handler
    CHECK_EQ((c->call<Env, uint32_t>(0x8C012500)), 9005u);
    CHECK_EQ(chip.tra, 42u * 4);
}

// With SR.BL set the console would start again from its ROM. The layer goes on, and says so once.
TEST_CASE(while_blocked) {
    Console c;
    Log log;
    c->functions().set(0x8C012500, sub_8C012500);
    c->functions().set(kGeneralVector, general_handler);
    CHECK_EQ((c->call<Env, uint32_t>(0x8C012500)), 9005u);
    c->call<Env, uint32_t>(0x8C012500);
    CHECK_EQ(log.count("trapa #42 at 8C012504 while exceptions are blocked"), 1u);
    CHECK_EQ(log.count("writes A8 to FF000020"), 1u);              // and no chip was added
}

TEST_MAIN_BEGIN
RUN(the_handler_of_the_guest);
RUN(the_port_answers);
RUN(while_blocked);
TEST_MAIN_END
