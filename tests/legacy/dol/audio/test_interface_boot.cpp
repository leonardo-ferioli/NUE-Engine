// What the console's operating system and the libraries of a game do with the DSP before the first sound: the check of __OSInitAudioSystem, step by step, the memory card,
// and programs that take turns.
#include "nue_test.h"
#include "test_common.hpp"

#include <string>

using namespace audio_test;

namespace {
struct Console : Sound {
    explicit Console(bool wii = false) : Sound(wii) { dsp->add_programs(common_programs()); }
    void pass(uint64_t ticks) { console.clock.advance(ticks); }
};
}  // namespace

TEST_CASE(the_operating_system_starts_the_sound) {
    for (const bool wii : {false, true}) {
        Console s(wii);
        std::vector<uint8_t> stub(128);
        const uint8_t sends[] = {0x16, 0xFC, 0x00, 0x54, 0x16, 0xFD, 0x43, 0x48};
        std::memcpy(&stub[0x40], sends, sizeof(sends));
        put(s.console.memory, 0x01000000, stub);

        s.cpu.write(0x12, 67);
        s.cpu.control(0x8AC);
        s.cpu.control(s.cpu.control() | 1);
        CHECK(!(s.cpu.control() & 1));
        s.cpu.write(0, 0);
        CHECK(!s.cpu.has_mail());                                   // the system waits for this
        for (int i = 0; i < 2; ++i) {
            s.cpu.audio_ram_dma(0x01000000, 0, 32, false);
            CHECK(!s.cpu.raised(Processor::kAram));
            s.pass(40);
            CHECK(s.cpu.raised(Processor::kAram));
            s.cpu.control(s.cpu.control());                         // which acknowledges what it reads
            CHECK(!s.cpu.raised(Processor::kAram));
        }
        s.cpu.control(s.cpu.control() & ~0x800u);                   // the DSP gets the stub
        CHECK(s.cpu.control() & 0x400);
        s.pass(200);
        CHECK(!(s.cpu.control() & 0x400));
        CHECK(!s.cpu.has_mail());
        s.cpu.control(s.cpu.control() & ~4u);                       // and runs it
        CHECK_EQ(s.cpu.receive(), 0x80544348u);
        s.cpu.control(s.cpu.control() | 4);
        s.cpu.control(0x8AC);
        s.cpu.control(s.cpu.control() | 1);
        CHECK_EQ(s.cpu.control(), 0x804u);
        CHECK_EQ(s.console.interrupts.cause, 0u);

        CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);               // the DSP library comes later, and finds the ROM
    }
}

TEST_CASE(a_card_is_mounted) {
    Console s;
    Memory& memory = s.console.memory;
    put(memory, 0x3000, forged(kCardUnlock));
    put_words(memory, 0x2000, {0x80002100, 8, 0, 0x80002200});
    put_words(memory, 0x2200, {0xFFFFFFFF});
    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);
    s.cpu.boot(0x3000, 32);
    CHECK(s.line());
    s.cpu.acknowledge(Processor::kMail);
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
    s.cpu.send(0xFF000000);
    s.cpu.send(0x80002000);
    CHECK(s.line());
    s.cpu.acknowledge(Processor::kMail);
    CHECK_EQ(s.cpu.receive(), 0xDCD10003u);
    CHECK_EQ(word(memory, 0x2200), 0u);
    s.cpu.send(0xCDD10002);                                         // no other task: back to the ROM
    CHECK_EQ(s.cpu.receive(), 0x8071FEEDu);
    CHECK(!s.line());
}

// Two programs of the test under the SDK's scheduler, as a game's music has to step aside for a memory card.
namespace {
struct Turn final : DspProgram {
    Turn(char name_, DspPort port_) : name(name_), port(std::move(port_)) {}
    ~Turn() override { story += '-'; story += name; }
    void start() override { story += '+'; story += name; tell(0xDCD10000); }
    void mail(uint32_t value) override {
        story += name;
        if (value == 0x99) tell(0xDCD10002);
        if (value == 0x88) tell(0xDCD10003);
        if (value == 0xCDD10003) story += '!';
    }
    void resume() override { story += '~'; story += name; }
    void tell(uint32_t mail) { port.mail(mail); port.interrupt(); }
    const char name;
    DspPort port;
    static inline std::string story;
};
std::unique_ptr<DspProgram> make_turn(std::span<const uint8_t> code, DspPort port) { return std::make_unique<Turn>(char(code[0]), std::move(port)); }
constexpr MakeProgram kTurn[] = {make_turn};
}  // namespace

TEST_CASE(programs_take_turns) {
    Turn::story.clear();
    {
        Sound s;
        s.dsp->add_programs(kTurn);
        const uint8_t a = 'a', b = 'b';
        put(s.console.memory, 0x3000, {&a, 1});
        put(s.console.memory, 0x4000, {&b, 1});
        const auto answer = [&s](uint32_t expected) {
            CHECK(s.line());
            s.cpu.acknowledge(Processor::kMail);
            CHECK_EQ(s.cpu.receive(), expected);
            CHECK(!s.cpu.has_mail());
        };
        const auto change = [&s](std::initializer_list<uint32_t> words) {
            s.cpu.send(0xCDD10001);
            for (const uint32_t word : words) s.cpu.send(word);
        };
        CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);
        s.cpu.boot(0x3000, 64);
        answer(0xDCD10000);
        s.cpu.send(0x01);
        s.cpu.send(0x99);
        answer(0xDCD10002);
        // a's data are kept at 5000; b begins
        change({0x5000, 0x2000, 0, 0x4000, 32, 0, 0x10, 0, 0, 0});
        answer(0xDCD10000);
        s.cpu.send(0x88);
        answer(0xDCD10003);
        // nothing of b is kept; a goes on
        change({0, 0, 0, 0x3000, 64, 0, 0x30, 0x5000, 0x2000, 0});
        answer(0xDCD10001);
        s.cpu.send(0x01);
        s.cpu.send(0x99);
        answer(0xDCD10002);
        s.cpu.send(0xCDD10003);                                     // nobody else wants the DSP
        s.cpu.send(0x01);
        s.cpu.send(0x88);
        answer(0xDCD10003);
        s.cpu.send(0xCDD10002);
        CHECK_EQ(s.cpu.receive(), 0x8071FEEDu);
    }
    CHECK_STR(Turn::story.c_str(), "+aaa+bb-b~aaaa!aa-a");
}

// The mailboxes that the programs were given, kept by the test: a model may use its own from an event of the clock when it is not its turn.
namespace {
std::vector<std::unique_ptr<DspPort>> kept;
constexpr MakeProgram kKeep[] = {[](std::span<const uint8_t>, DspPort port) -> std::unique_ptr<DspProgram> {
    kept.push_back(std::make_unique<DspPort>(std::move(port)));
    return nullptr;
}};
}  // namespace

TEST_CASE(a_program_that_waits_is_not_heard) {
    kept.clear();
    Sound s;
    s.dsp->add_programs(kKeep);
    s.dsp->add_programs(kTurn);
    const uint8_t a = 'a', b = 'b';
    put(s.console.memory, 0x3000, {&a, 1});
    put(s.console.memory, 0x4000, {&b, 1});
    CHECK_EQ(s.cpu.reset_and_run(), 0x8071FEEDu);
    s.cpu.boot(0x3000, 64);
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
    s.cpu.send(0x99);
    CHECK_EQ(s.cpu.receive(), 0xDCD10002u);
    s.cpu.send(0xCDD10001);
    for (const uint32_t word : {0x5000u, 0x2000u, 0u, 0x4000u, 32u, 0u, 0x10u, 0u, 0u, 0u}) s.cpu.send(word);
    CHECK_EQ(s.cpu.receive(), 0xDCD10000u);
    s.cpu.acknowledge(Processor::kMail);
    CHECK_EQ(kept.size(), 2u);
    kept.front()->mail(0x12345678);
    kept.front()->interrupt();
    CHECK(!s.cpu.has_mail());
    CHECK(!s.line());
    kept.back()->mail(0x12345678);
    CHECK_EQ(s.cpu.receive(), 0x92345678u);
    kept.clear();
}

TEST_MAIN_BEGIN
RUN(the_operating_system_starts_the_sound);
RUN(a_card_is_mounted);
RUN(programs_take_turns);
RUN(a_program_that_waits_is_not_heard);
TEST_MAIN_END
