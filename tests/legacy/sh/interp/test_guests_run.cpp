// How the interpreter is called: where Interpreter::run stops, when it asks the host for the time, what stops a program for good; and fall_back with an address that the host waits for. Small programs that the test assembles and
// runs, without the recompiler.
#include "asm/assembler.hpp"
#include "nue_legacy/sh/exceptions.hpp"
#include "nue_legacy/sh/interp/fall_back.hpp"
#include "nue_test.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

namespace {

constexpr uint32_t kCode = 0x1000;

class QuietHost final : public Host {
public:
    std::vector<uint32_t> asked;                                   // where the program was at each checkpoint
    std::function<void(Context&)> answer;
    void run(Context&, uint8_t*, uint32_t) override {}
    void checkpoint(Context& ctx, uint8_t*) override { asked.push_back(ctx.pc); if (answer) answer(ctx); }
    void sleep(Context&, uint8_t*) override {}
    uint64_t read(Context&, uint32_t, unsigned) override { return 0; }
    void write(Context&, uint32_t, uint64_t, unsigned) override {}
};

struct Machine {
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x4000);
    QuietHost host;
    Context ctx;
    const interp::Interpreter interpreter;

    explicit Machine(Profile p) : interpreter(p, p == Profile::sh2 ? interp::make_access<FlatBigEndianMemory>() : interp::make_access<FlatMemory>()) {
        ctx.host = &host;
        ctx.pc = kCode;
        ctx.pr = kHostReturn;
        ctx.r[15] = 0x800;
        ctx.yield_at = UINT64_MAX;
    }
    void put(Assembler& a) { const std::vector<uint8_t>& bytes = a.bytes(); std::copy(bytes.begin(), bytes.end(), memory.begin() + kCode); }
    uint8_t* base() { return memory.data(); }
    void run(uint32_t until = kHostReturn, bool (*leave)(void*, uint32_t) = nullptr, void* user = nullptr) { interpreter.run(ctx, base(), until, leave, user); }
};

// Five sums, then a jump over one more, with a sum in its slot.
void sums(Machine& m, Profile p) {
    Assembler a(kCode, p);
    const auto over = a.label();
    for (int k = 0; k < 5; ++k) a.add(1, r0);                      // 1000 to 1008
    a.bra(over); a.add(10, r0);                                    // 100A
    a.add(100, r0);
    a.bind(over); a.rts(); a.add(20, r0);                          // 1010
    m.put(a);
}

// The text of the error that ends the program, or nothing.
void refuse(const char* text) { throw std::runtime_error(text); }
std::string stopped(Machine& m) {
    nue::legacy::machine::set_fatal_handler(refuse);
    std::string text;
    try { for (int k = 0; k < 8 && m.ctx.pc != kHostReturn; ++k) m.interpreter.step(m.ctx, m.base()); } catch (const std::runtime_error& e) { text = e.what(); }
    nue::legacy::machine::set_fatal_handler(nullptr);
    return text;
}
bool says(const std::string& text, const char* word) {
    if (text.find(word) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), word);
    return false;
}

}  // namespace

TEST_CASE(until) {
    for (const Profile p : {Profile::sh2, Profile::sh4}) {
        Machine m(p);
        sums(m, p);
        m.run(kCode);                                              // it is there already
        CHECK_EQ(m.ctx.cycles, uint64_t(0));
        m.run(kCode + 6);
        CHECK(m.ctx.pc == kCode + 6 && m.ctx.r[0] == 3 && m.ctx.cycles == 3);
        m.run();
        CHECK(m.ctx.pc == kHostReturn && m.ctx.r[0] == 35 && m.ctx.cycles == 9);
        CHECK(m.host.asked.empty());
    }
}

TEST_CASE(leave) {
    Machine m(Profile::sh2);
    sums(m, Profile::sh2);
    std::vector<uint32_t> places;
    m.run(kHostReturn, [](void* user, uint32_t address) { static_cast<std::vector<uint32_t>*>(user)->push_back(address); return address == kCode + 0x10; }, &places);
    CHECK(m.ctx.pc == kCode + 0x10 && m.ctx.r[0] == 15);
    const std::vector<uint32_t> expected = {0x1000, 0x1002, 0x1004, 0x1006, 0x1008, 0x100A, 0x1010};         // never the slot
    CHECK(places == expected);
}

TEST_CASE(the_time) {
    Machine m(Profile::sh4);
    sums(m, Profile::sh4);
    m.ctx.yield_at = 2;
    m.host.answer = [](Context& ctx) { ctx.yield_at += 2; };
    m.run();
    const std::vector<uint32_t> every_second = {0x1004, 0x1008, 0x1010};                                     // at 2, at 4, and at 7: 6 lies between the jump and its slot
    CHECK(m.host.asked == every_second);
    CHECK_EQ(m.ctx.r[0], 35u);

    Machine nobody(Profile::sh4);                                  // a host that leaves the deadline where it is: it is asked before every instruction, and the program goes on
    sums(nobody, Profile::sh4);
    nobody.ctx.yield_at = 0;
    nobody.run();
    CHECK(nobody.host.asked.size() == 7 && nobody.ctx.r[0] == 35);
}

TEST_CASE(parked) {
    Machine m(Profile::sh2);
    sums(m, Profile::sh2);
    m.ctx.yield_at = 3;
    m.host.answer = [](Context& ctx) { ctx.yield_at = UINT64_MAX; park(ctx); };
    m.run();
    CHECK(m.ctx.pc == kParked && m.ctx.parked == kCode + 6 && m.ctx.r[0] == 3);
    m.run();                                                       // still
    CHECK_EQ(m.ctx.r[0], 3u);
    unpark(m.ctx);
    m.run();
    CHECK(m.ctx.pc == kHostReturn && m.ctx.r[0] == 35);
}

// A bridge without translated code: it enters the interrupt and returns, and the handler is interpreted where the program was.
TEST_CASE(an_interrupt_without_a_table) {
    Machine m(Profile::sh2);
    Assembler a(kCode, Profile::sh2);
    const auto loop = a.label(), handler = a.label();
    a.mov(20, r1);
    a.bind(loop); a.add(1, r0); a.dt(r1); a.bf(loop);
    a.rts(); a.nop();
    a.bind(handler); a.add(1, r2); a.rte(); a.nop();
    m.put(a);
    m.ctx.sr = 0;
    m.ctx.vbr = 0x200;
    store_memory<FlatBigEndianMemory, uint32_t>(m.base(), 0x200 + 4 * 70, a.address_of(handler));
    m.ctx.yield_at = 10;
    m.host.answer = [&m](Context& ctx) {
        const bool due = ctx.cycles >= 10 && !ctx.r[2];
        ctx.yield_at = due ? ctx.yield_at : UINT64_MAX;
        if (due && accepts<Profile::sh2>(ctx, Interrupt{8, 70, 0})) enter_interrupt<Profile::sh2, FlatBigEndianMemory>(ctx, m.base(), Interrupt{8, 70, 0});
    };
    m.run();
    CHECK(m.ctx.pc == kHostReturn && m.ctx.r[0] == 20 && m.ctx.r[2] == 1 && m.ctx.r[15] == 0x800);
    CHECK_EQ(m.ctx.cycles, uint64_t(1 + 3 * 20 + 2 + 3));
}

TEST_CASE(what_stops_a_program) {
    const auto program = [](Profile p, const std::function<void(Assembler&)>& write) { auto m = std::make_unique<Machine>(p); Assembler a(kCode, p); write(a); m->put(a); return m; };
    std::string text = stopped(*program(Profile::sh2, [](Assembler& a) { a.nop(); a.half(0xF00F); }));
    CHECK(says(text, "F00F") && says(text, "00001002") && says(text, "sh2"));
    text = stopped(*program(Profile::sh2, [](Assembler& a) { a.op(Op::shad, r1, r2); }));                    // the SH-4 has it
    CHECK(says(text, "00001000"));
    CHECK(stopped(*program(Profile::sh4, [](Assembler& a) { a.op(Op::shad, r1, r2); a.rts(); a.nop(); })).empty());
    text = stopped(*program(Profile::sh4, [](Assembler& a) { a.rts(); a.rts(); }));
    CHECK(says(text, "rts at 00001002") && says(text, "delay slot"));
    text = stopped(*program(Profile::sh4, [](Assembler& a) { a.rts(); a.op(Op::mova, 0, 0, 1); }));          // the SH-2 has a meaning for it
    CHECK(says(text, "mova") && says(text, "delay slot"));
    CHECK(stopped(*program(Profile::sh2, [](Assembler& a) { a.rts(); a.op(Op::mova, 0, 0, 1); })).empty());
    text = stopped(*program(Profile::sh2, [](Assembler& a) { a.rts(); a.half(0xF00F); }));
    CHECK(says(text, "F00F") && says(text, "delay slot"));
    text = stopped(*program(Profile::sh4, [](Assembler& a) { a.mov(3, r1); a.jmp(r1); a.nop(); }));
    CHECK(says(text, "00000003") && says(text, "odd"));
}

// Nothing is in the table. The program ends with a jump to where the host waits, not with a return.
TEST_CASE(fall_back_until) {
    Machine m(Profile::sh4);
    Assembler a(kCode, Profile::sh4);
    const auto inner = a.label();
    a.push_pr(); a.bsr(inner); a.add(1, r0); a.pop_pr(); a.jmp(r4); a.add(4, r0);
    a.bind(inner); a.rts(); a.add(2, r0);
    m.put(a);
    const FunctionTable nothing(0x1FFFFFFFu);
    m.ctx.r[4] = 0x3000;
    interp::fall_back(m.interpreter, nothing, m.ctx, m.base(), 0x3000);
    CHECK(m.ctx.pc == 0x3000 && m.ctx.r[0] == 7 && m.ctx.pr == kHostReturn);
    // As a function that somebody calls: it returns to him, wherever that is.
    m.ctx.pc = kCode + 12;
    m.ctx.pr = 0x2222;
    interp::fall_back(m.interpreter, nothing, m.ctx, m.base());
    CHECK(m.ctx.pc == 0x2222 && m.ctx.r[0] == 9);
}

TEST_MAIN_BEGIN
RUN(until);
RUN(leave);
RUN(the_time);
RUN(parked);
RUN(an_interrupt_without_a_table);
RUN(what_stops_a_program);
RUN(fall_back_until);
TEST_MAIN_END
