// The way of a program to the DSP, mail by mail, and the mailboxes with their interrupt.
#include "nue_test.h"
#include "test_common.hpp"

using namespace audio_test;

namespace {
// A model that does what the test says, and keeps what it gets.
struct Fake final : DspProgram {
    Fake(std::span<const uint8_t> code_, DspPort port_) : code(code_.begin(), code_.end()), port(std::move(port_)) { last = this; }
    ~Fake() override { ++ended; if (last == this) last = nullptr; }
    void start() override { ++started; }
    void mail(uint32_t value) override { mails.push_back(value); }
    void signal() override { ++signals; }
    std::vector<uint8_t> code;
    DspPort port;
    std::vector<uint32_t> mails;
    int started = 0, signals = 0;
    static inline Fake* last = nullptr;
    static inline int ended = 0;
};
std::unique_ptr<DspProgram> make_fake(std::span<const uint8_t> code, DspPort port) {
    if (code.empty() || code[0] != 0x77) return nullptr;
    return std::make_unique<Fake>(code, std::move(port));
}
constexpr MakeProgram kFake[] = {make_fake};

struct WithFake : Sound {
    WithFake() {
        dsp->add_programs(kFake);
        std::vector<uint8_t> code(96);
        for (size_t i = 0; i < code.size(); ++i) code[i] = uint8_t(0x77 + i);
        put(console.memory, 0x3000, code);
    }
    Fake& run() {
        CHECK_EQ(cpu.reset_and_run(), 0x8071FEEDu);
        cpu.boot(0x80003000, 96);
        CHECK(Fake::last != nullptr);
        if (!Fake::last) std::exit(1);
        return *Fake::last;
    }
};
}  // namespace

TEST_CASE(from_the_reset_to_the_program) {
    WithFake s;
    CHECK_EQ(s.cpu.control(), 0x0804u);                             // as the console starts: halted, in the ROM
    CHECK(!s.cpu.has_mail());
    s.cpu.control(0x09AD);                                          // a reset, still halted
    CHECK_EQ(s.cpu.control() & 1, 0u);
    CHECK(!s.cpu.has_mail());                                       // the ROM cannot speak yet
    s.cpu.control(0x0950);
    CHECK(s.cpu.has_mail());
    CHECK_EQ(s.console.interrupts.cause, 0u);                       // the ROM sends no interrupt
    CHECK_EQ(s.cpu.read(4), 0x8071u);
    CHECK_EQ(s.cpu.read(4), 0x8071u);                               // the upper half may be looked at as often as one likes
    CHECK_EQ(s.cpu.read(6), 0xFEEDu);
    CHECK(!s.cpu.has_mail());
    CHECK_EQ(s.cpu.read(4), 0x0071u);

    const uint32_t mails[] = {0x80F3A001, 0x80003000, 0x80F3C002, 0, 0x80F3A002, 96, 0x80F3B002, 0, 0x80F3D001, 0x10};
    for (const uint32_t mail : mails) {
        CHECK(Fake::last == nullptr);
        s.cpu.send(mail);
        CHECK(s.cpu.sent());
        CHECK(!s.cpu.has_mail());
    }
    CHECK(Fake::last != nullptr);
    if (!Fake::last) return;
    Fake& program = *Fake::last;
    CHECK_EQ(program.started, 1);
    CHECK_EQ(program.code.size(), 96u);
    CHECK_EQ(program.code[95], uint8_t(0x77 + 95));
    CHECK_EQ(program.port.audio_ram.size(), size_t(16) << 20);
    CHECK_EQ(program.mails.size(), 0u);

    program.port.mail(0xDCD10000);
    program.port.interrupt();
    CHECK(s.line());
    CHECK(s.cpu.raised(Processor::kMail));
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
    CHECK(s.line());                                                // until it is acknowledged
    s.cpu.acknowledge(Processor::kMail);
    CHECK(!s.line());
    CHECK(!s.cpu.raised(Processor::kMail));

    s.cpu.send(0xBABE0180);
    s.dsp->write(0, 0x80004000, 4);                                 // both halves in one access
    CHECK_EQ(program.mails.size(), 2u);
    CHECK_EQ(program.mails[0], 0xBABE0180u);
    CHECK_EQ(program.mails[1], 0x80004000u);
    program.port.mail(0x12345678);
    CHECK_EQ(s.dsp->read(4, 4), 0x92345678u);                       // bit 31 says that it is there
    CHECK_EQ(s.dsp->read(4, 4), 0x12345678u);
}

TEST_CASE(mails_wait_with_their_interrupts) {
    WithFake s;
    Fake& program = s.run();
    program.port.mail(0xDCD10001);
    program.port.interrupt();
    program.port.mail(0x00000002);
    program.port.mail(0xDCD10003);
    program.port.interrupt();
    CHECK_EQ(s.raised(), 1u);
    s.cpu.acknowledge(Processor::kMail);
    CHECK_EQ(s.cpu.receive(), 0xDCD10001u);
    CHECK_EQ(s.raised(), 1u);                                       // the second mail has none
    CHECK_EQ(s.cpu.receive(), 0x80000002u);
    CHECK_EQ(s.raised(), 2u);                                       // and the third has come with its own
    CHECK_EQ(s.cpu.receive(), 0xDCD10003u);
    CHECK(!s.cpu.has_mail());
    s.cpu.acknowledge(Processor::kMail);
    program.port.interrupt();                                       // with no mail to wait for
    CHECK_EQ(s.raised(), 3u);
}

TEST_CASE(masks) {
    WithFake s;
    Fake& program = s.run();
    s.cpu.control(0x0800);
    program.port.interrupt();
    CHECK(!s.line());
    CHECK(s.cpu.raised(Processor::kMail));                          // it is remembered
    s.cpu.control(0x0900);
    CHECK(s.line());
    s.cpu.control(0x0800);
    CHECK(!s.line());
    s.cpu.control(0x0980);
    CHECK_EQ(s.cpu.control(), 0x0900u);
    CHECK(!s.line());
}

TEST_CASE(a_halted_dsp) {
    WithFake s;
    Fake& program = s.run();
    s.cpu.control(0x0954);
    s.cpu.send(0x11112222);
    CHECK(!s.cpu.sent());                                           // the mail lies in the box
    CHECK_EQ(program.mails.size(), 0u);
    program.port.mail(0x33334444);
    CHECK(!s.cpu.has_mail());
    s.cpu.control(0x0956);
    CHECK(s.cpu.control() & 2);
    CHECK_EQ(program.signals, 0);
    s.cpu.control(0x0950);
    CHECK_EQ(s.cpu.control(), 0x0950u);
    CHECK_EQ(program.signals, 1);
    CHECK_EQ(program.started, 1);                                   // it goes on, and does not begin again
    CHECK(s.cpu.sent());
    CHECK_EQ(program.mails.size(), 1u);
    CHECK_EQ(s.cpu.receive(), 0xB3334444u);
}

TEST_CASE(a_reset_ends_a_program) {
    WithFake s;
    s.run().port.mail(0x00000001);
    const int ended = Fake::ended;
    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);                   // and not the mail that nobody read
    CHECK_EQ(Fake::ended, ended + 1);
    CHECK(Fake::last == nullptr);
    CHECK(!s.cpu.has_mail());
}

TEST_CASE(a_program_that_nobody_knows) {
    WithFake s;
    put(s.console.memory, 0x5000, forged(0x01020304));
    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);
    s.cpu.boot(0x80005000, 32);
    CHECK(s.line());
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
    s.cpu.acknowledge(Processor::kMail);
    s.cpu.send(0xBABE0020);
    s.cpu.send(0x80001000);
    CHECK(s.cpu.sent());
    CHECK(!s.cpu.has_mail());
    CHECK(!s.line());

    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);                   // one that is not even in memory
    s.cpu.boot(0x81FFFFF0, 64);
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
}

TEST_CASE(the_rom_and_nonsense) {
    WithFake s;
    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);
    s.cpu.send(0x12345678);
    CHECK_EQ(s.cpu.receive(), 0xFEEE5678u);
    s.cpu.send(0x80F3FFFF);                                         // a pair nobody knows is a pair all the same
    s.cpu.send(0x12345678);
    CHECK(!s.cpu.has_mail());
    s.cpu.boot(0x80003000, 96);
    CHECK(Fake::last != nullptr);
}

TEST_CASE(odd_accesses) {
    WithFake s;
    s.run().port.mail(0x12345678);
    CHECK_EQ(s.dsp->read(4, 1), 0x92u);
    CHECK_EQ(s.dsp->read(5, 1), 0x34u);
    s.dsp->write(0x0B, 0, 1);                                       // left out, and said in the log
    CHECK_EQ(s.cpu.control(), 0x0950u);
    s.cpu.write(4, 0);
    CHECK(s.cpu.has_mail());
    CHECK_EQ(s.cpu.read(0x1FE), 0u);
}

TEST_MAIN_BEGIN
RUN(from_the_reset_to_the_program);
RUN(mails_wait_with_their_interrupts);
RUN(masks);
RUN(a_halted_dsp);
RUN(a_reset_ends_a_program);
RUN(a_program_that_nobody_knows);
RUN(the_rom_and_nonsense);
RUN(odd_accesses);
TEST_MAIN_END
