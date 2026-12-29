// The small programs by themselves, with a mailbox of the test: what they say, when they interrupt, and what they leave in memory.
#include "common/programs.hpp"
#include "common/third_party/fix94/joyboot_key.hpp"
#include "nue_test.h"
#include "test_common.hpp"

using namespace audio_test;

namespace {
struct Mailbox {
    TestMachine console;
    std::vector<uint32_t> mails;
    std::vector<size_t> interrupts;                                 // after how many mails
    std::unique_ptr<DspProgram> program;
    DspPort port() {
        return {console.machine, {}, [this](uint32_t mail) { mails.push_back(mail); }, [this] { interrupts.push_back(mails.size()); }};
    }
    // As the device does it: the first maker that knows the program.
    bool run(std::span<const uint8_t> code) {
        for (const MakeProgram maker : common_programs())
            if ((program = maker(code, port()))) { program->start(); return true; }
        return false;
    }
};
}  // namespace

TEST_CASE(the_number_of_a_program) {
    const uint8_t two[] = {1, 2};
    CHECK_EQ(program_hash({}), 0u);
    CHECK_EQ(program_hash({two, 1}), 8u);
    CHECK_EQ(program_hash(two), 80u);
    const uint8_t round[] = {0x80, 0, 0, 0, 0, 0, 0, 0, 0};         // 27 bits to the left, from bit 7
    CHECK_EQ(program_hash(round), 0x4u);
    for (const uint32_t hash : {kCardUnlock, kCardUnlockWii, kGbaHandshake, 0xFFFFFFFFu, 0x12345678u}) CHECK_EQ(program_hash(forged(hash)), hash);
}

TEST_CASE(a_stranger_is_nobodys) {
    Mailbox box;
    CHECK(!box.run(forged(0x12345678)));
    CHECK(!box.run({}));
    CHECK(!box.run(std::vector<uint8_t>(7)));
}

TEST_CASE(the_stub_says_its_word) {
    Mailbox box;
    std::vector<uint8_t> code(1024);
    const uint8_t sends[] = {0x16, 0xFC, 0x00, 0x54, 0x16, 0xFD, 0x43, 0x48};
    std::memcpy(&code[0x36], sends, sizeof(sends));
    CHECK(box.run(code));
    CHECK_EQ(box.mails.size(), 1u);
    CHECK_EQ(box.mails[0], 0x00544348u);
    CHECK_EQ(box.interrupts.size(), 0u);
    code[0x37] = 0xFB;
    CHECK(!Mailbox().run(code));
}

TEST_CASE(a_card_is_unlocked) {
    for (const uint32_t hash : {kCardUnlock, kCardUnlockWii}) {
        Mailbox box;
        Memory& memory = box.console.memory;
        put_words(memory, 0x2000, {0x80003000, 8, 0, 0x80004000});
        put_words(memory, 0x4000, {0xAAAAAAAA, 0xBBBBBBBB});
        CHECK(box.run(forged(hash)));
        CHECK_EQ(box.mails.size(), 1u);
        CHECK_EQ(box.mails[0], 0xDCD10000u);
        CHECK_EQ(box.interrupts.size(), 1u);
        box.program->mail(0x12340000);                              // it waits for FFxx
        box.program->mail(0xFF000000);
        CHECK_EQ(box.mails.size(), 1u);
        box.program->mail(0x80002000);
        CHECK_EQ(box.mails.size(), 2u);
        CHECK_EQ(box.mails.back(), 0xDCD10003u);
        CHECK_EQ(box.interrupts.size(), 2u);
        CHECK_EQ(box.interrupts.back(), 2u);                        // after its mail
        CHECK_EQ(word(memory, 0x4000), 0u);
        CHECK_EQ(word(memory, 0x4004), 0xBBBBBBBBu);
    }
    Mailbox lost;                                                   // words that are not in memory: the library is not left waiting
    CHECK(lost.run(forged(kCardUnlock)));
    lost.program->mail(0xFF000000);
    lost.program->mail(0x81FFFFF8);
    CHECK_EQ(lost.mails.back(), 0xDCD10003u);
}

TEST_CASE(a_game_boy_advance_is_answered) {
    Mailbox box;
    Memory& memory = box.console.memory;
    put_words(memory, 0x2000, {0x11223344, 3, 0xFFFFFFFF /* -1 */, 0x0FFC /* 0x1000 in pairs of words */, 0x80004000});
    CHECK(box.run(forged(kGbaHandshake)));
    CHECK_EQ(box.mails.size(), 1u);
    box.program->mail(0xABBA0000);
    CHECK_EQ(box.mails.size(), 1u);
    box.program->mail(0x00002000);
    CHECK_EQ(box.mails.size(), 2u);
    CHECK_EQ(box.mails.back(), 0xDCD10003u);
    CHECK_EQ(box.interrupts.size(), 2u);
    CHECK_EQ(word(memory, 0x4000), 0x44332211u ^ 0x6F646573u);
    CHECK_EQ(word(memory, 0x4004), 0x94DCE6B3u);                    // what the console's own programs send for this length and this logo

    Mailbox still;                                                  // a colour that stays
    put_words(still.console.memory, 0x2000, {0, 0, 0, 0x1000, 0x80004000});
    CHECK(still.run(forged(kGbaHandshake)));
    still.program->mail(0xABBA0000);
    still.program->mail(0x80002000);
    CHECK_EQ(word(still.console.memory, 0x4004), 0xDC94E6B3u);
}

// Numbers of calckey() in the source this comes from, turned to the console's order.
TEST_CASE(the_key_of_a_length) {
    using audio::joyboot_key;
    CHECK_EQ(joyboot_key(0x200, 0x1C), 0xD9CFE1CBu);
    CHECK_EQ(joyboot_key(0x208, 0x1C), 0xD8CFE1CAu);
    CHECK_EQ(joyboot_key(0x2200, 0x1C), 0xA1CFE9CBu);
    CHECK_EQ(joyboot_key(0x12340, 0x1C), 0xC9CFA9E3u);
    CHECK_EQ(joyboot_key(0x20200, 0x1C), 0xD8CEE1CBu);
    CHECK_EQ(joyboot_key(0x40000, 0x1C), 0x97DD9AB3u);
    CHECK_EQ(joyboot_key(0, 0x1C), joyboot_key(0x200, 0x1C));
}

TEST_MAIN_BEGIN
RUN(the_number_of_a_program);
RUN(a_stranger_is_nobodys);
RUN(the_stub_says_its_word);
RUN(a_card_is_unlocked);
RUN(a_game_boy_advance_is_answered);
RUN(the_key_of_a_length);
TEST_MAIN_END
