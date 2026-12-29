// The list of frames for the controllers. The devices are written here: they keep what they were sent and answer with words that name themselves. The lists are the ones that programs write, entry by entry; how
// long a list may take is counted from the bits on the wires.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
namespace machine = nue::legacy::machine;

namespace {

constexpr uint32_t kList = 0x6C04, kByBlank = 0x6C10, kOn = 0x6C14, kStart = 0x6C18, kSystem = 0x6C80, kAgain = 0x6C88, kWindow = 0x6C8C, kOrder = 0x6CE8;
constexpr uint32_t kListAt = 0x0C008000, kAnswers = 0x0C009000;
constexpr uint32_t kLast = 0x80000000u, kGun = 0x200, kReset = 0x300, kGunBack = 0x400, kNothing = 0x700;
constexpr uint32_t kNobody = 0xFFFFFFFF;

class Controllers final : public MapleBus {
public:
    struct Sent {
        unsigned port;
        std::vector<uint32_t> words;
    };
    struct Gun {
        unsigned port;
        bool takes;
        bool operator==(const Gun&) const = default;
    };
    explicit Controllers(machine::Bus& bus) : bus_(bus) {}
    std::vector<Sent> sent;
    std::vector<uint64_t> when;
    std::vector<Gun> guns;
    uint32_t answer_words[4] = {};                                 // 0: nothing is plugged in there

    uint32_t exchange(unsigned port, const uint32_t* frame, uint32_t words, uint32_t reply[256]) override {
        sent.push_back({port, std::vector<uint32_t>(frame, frame + words)});
        when.push_back(bus_.now());
        for (uint32_t i = 0; i < answer_words[port]; ++i) reply[i] = word(port, i);
        return answer_words[port];
    }
    void light_gun(unsigned port, bool takes) override { guns.push_back({port, takes}); }
    static uint32_t word(unsigned port, uint32_t i) { return 0xA0B00000u | port << 16 | i << 4 | 5; }

private:
    machine::Bus& bus_;
};

struct Setup : Rig {
    explicit Setup(const system::HollySettings& settings = {}) : Rig(settings), controllers(bus) {
        holly.set_maple(&controllers);
        set(kList, kListAt);
        set(kOn, 1);
    }
    Controllers controllers;

    bool answered(uint32_t address, unsigned port, uint32_t words) {
        for (uint32_t i = 0; i < words; ++i) if (word(address + 4 * i) != Controllers::word(port, i)) return false;
        return true;
    }
    void list(const std::vector<uint32_t>& words) { put(kListAt, words); }
};

// Cycles: a frame has three bytes around its words. 2 Mbit/s are 100 cycles a bit; a device sends 740 kbit/s.
uint64_t out(uint32_t bytes) { return uint64_t(bytes) * 8 * 100; }
uint64_t in(uint32_t bytes) { return uint64_t(bytes) * 8 * 200000 / 740; }
constexpr uint64_t kPatience = 0x3A98 * 4;                         // the wait for an answer that does not come: steps of 20 ns, as many as the register holds at the start
bool near_to(uint64_t a, uint64_t b) { return a + 40 > b && b + 40 > a; }

uint32_t turned(uint32_t v) { return v << 24 | (v & 0xFF00u) << 8 | (v >> 8 & 0xFF00u) | v >> 24; }

}  // namespace

TEST_CASE(a_question_and_an_answer) {
    Setup c;
    c.controllers.answer_words[0] = 29;
    c.list({kLast | 0, kAnswers, 0x00002001});                     // "who are you", to the device at port 0
    c.put(kAnswers, {1, 2, 3});
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 1u);
    const uint64_t time = out(4 + 3) + in(29 * 4 + 3);
    c.bus.advance(time - 100);
    CHECK_EQ(c.word(kAnswers), 1u);                                // it is still on the wires
    CHECK_EQ(c.count(kMapleDmaDone), 0u);
    c.bus.advance(200);
    CHECK_EQ(c.count(kMapleDmaDone), 1u);
    CHECK_EQ(c.get(0x6900), 1u << 12);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK(c.answered(kAnswers, 0, 29));
    CHECK_EQ(c.word(kAnswers + 29 * 4), 0u);
    CHECK_EQ(c.controllers.sent.size(), size_t(1));
    CHECK_EQ(c.controllers.sent[0].port, 0u);
    CHECK((c.controllers.sent[0].words == std::vector<uint32_t>{0x00002001}));
    CHECK_EQ(c.bus.code_writes.size(), size_t(1));
    CHECK((c.bus.code_writes[0] == std::pair<uint32_t, uint32_t>(kAnswers, 29 * 4)));
}

// A request, five entries that have one word each, a port where nothing is, and a frame with data. Taking the entries of one word for frames would lose all that follows.
TEST_CASE(a_list_with_patterns) {
    Setup c;
    c.controllers.answer_words[1] = 3;
    c.controllers.answer_words[3] = 1;
    const std::vector<uint32_t> words = {
        1u << 16 | 1, kAnswers, 0x01002109, 0x01000000,            // "how are your buttons": two words
        kNothing, kReset | 2u << 16, kGun | 1u << 16 | 0x55, kGunBack | 1u << 16, kNothing,
        2u << 16, kAnswers + 0x100, 0x00002001,                    // nobody there
        kLast | 3u << 16 | 3, kAnswers + 0x200, 0x03002009, 0x11111111, 0x22222222, 0x33333333,
        kLast, 0xDEADBEEF, 0xDEADBEEF,                             // behind the end
    };
    c.list(words);
    c.set(kStart, 1);
    const uint64_t time = out(2 * 4 + 3) + in(3 * 4 + 3) + out(1) + out(1) + out(1 * 4 + 3) + kPatience + out(4 * 4 + 3) + in(1 * 4 + 3);
    CHECK(near_to(c.until(kMapleDmaDone, 1000000), time));
    CHECK_EQ(c.count(kMapleDmaDone), 1u);
    CHECK_EQ(c.controllers.sent.size(), size_t(3));
    if (c.controllers.sent.size() == 3) {
        CHECK_EQ(c.controllers.sent[0].port, 1u);
        CHECK((c.controllers.sent[0].words == std::vector<uint32_t>{0x01002109, 0x01000000}));
        CHECK_EQ(c.controllers.sent[1].port, 2u);
        CHECK_EQ(c.controllers.sent[2].port, 3u);
        CHECK((c.controllers.sent[2].words == std::vector<uint32_t>{0x03002009, 0x11111111, 0x22222222, 0x33333333}));
    }
    CHECK(c.answered(kAnswers, 1, 3));
    CHECK_EQ(c.word(kAnswers + 0x100), kNobody);
    CHECK_EQ(c.word(kAnswers + 0x104), 0u);
    CHECK(c.answered(kAnswers + 0x200, 3, 1));
    CHECK((c.controllers.guns == std::vector<Controllers::Gun>{{1, true}, {1, false}}));
    CHECK_EQ(c.get(0x6908), 0u);
}

TEST_CASE(nobody_plugged_in) {
    Rig rig;                                                       // not even a bus
    rig.set(kOn, 1);
    rig.set(kList, kListAt);
    rig.put(kListAt, {kLast, kAnswers, 0x00002001});
    rig.set(kStart, 1);
    rig.bus.advance(1000000);
    CHECK_EQ(rig.count(kMapleDmaDone), 1u);
    CHECK_EQ(rig.word(kAnswers), kNobody);
}

// SB_MMSEL 0: the frames lie in memory with the first byte of each word on top. The two words that Holly itself reads do not.
TEST_CASE(the_other_order_of_bytes) {
    Setup c;
    c.controllers.answer_words[0] = 5;
    c.set(kOrder, 0);
    c.list({kLast | 1, kAnswers, 0x09200001, 0x00000001});
    c.set(kStart, 1);
    c.bus.advance(1000000);
    CHECK((c.controllers.sent.size() == 1 && c.controllers.sent[0].words == std::vector<uint32_t>{0x01002009, 0x01000000}));
    for (uint32_t i = 0; i < 5; ++i) CHECK_EQ(c.word(kAnswers + 4 * i), turned(Controllers::word(0, i)));
}

TEST_CASE(slower_and_faster) {
    static constexpr struct { uint32_t speed; uint64_t times_two; } rows[] = {{0x000, 2}, {0x100, 4}, {0x200, 1}};
    for (const auto& row : rows) {
        Setup c;
        c.controllers.answer_words[0] = 1;
        c.set(kSystem, 0x3A980000 | row.speed);
        c.list({kLast | 249, kAnswers, 0xFA00200C});               // 250 words
        c.set(kStart, 1);
        CHECK(near_to(c.until(kMapleDmaDone, 10000000), out(1003) * row.times_two / 2 + in(7)));
    }
    Setup patient;                                                 // and how long it waits for nobody
    patient.set(kSystem, 50000u << 16);
    patient.list({kLast, kAnswers, 0x00002001});
    patient.set(kStart, 1);
    CHECK(near_to(patient.until(kMapleDmaDone, 10000000), out(7) + 200000));                      // 50000 steps of 20 ns are a millisecond
}

TEST_CASE(started_by_the_vertical_blank) {
    Setup c;
    c.controllers.answer_words[0] = 1;
    c.list({kLast, kAnswers, 0x00002001});
    c.set(kByBlank, 1);
    c.set(kStart, 1);                                              // the program's start does not count now
    c.bus.advance(100000);
    CHECK_EQ(c.controllers.sent.size(), size_t(0));
    c.bus.raise(kVBlankIn);
    CHECK_EQ(c.controllers.sent.size(), size_t(0));
    for (unsigned frame = 1; frame <= 3; ++frame) {
        c.bus.raise(kVBlankOut);
        CHECK_EQ(c.get(kStart), 1u);
        c.bus.advance(3333333);
        CHECK_EQ(c.controllers.sent.size(), size_t(frame));
        CHECK_EQ(c.count(kMapleDmaDone), frame);
    }
    c.set(kSystem, 0x3A981000);                                    // now each start has to be allowed
    for (int frame = 0; frame < 3; ++frame) {
        c.bus.raise(kVBlankOut);
        c.bus.advance(3333333);
    }
    CHECK_EQ(c.count(kMapleDmaDone), 4u);
    c.set(kAgain, 1);
    for (int frame = 0; frame < 3; ++frame) {
        c.bus.raise(kVBlankOut);
        c.bus.advance(3333333);
    }
    CHECK_EQ(c.count(kMapleDmaDone), 5u);
    c.set(kByBlank, 0);
    c.set(kAgain, 1);
    c.bus.raise(kVBlankOut);
    c.bus.advance(3333333);
    CHECK_EQ(c.count(kMapleDmaDone), 5u);
}

TEST_CASE(longer_than_a_picture) {
    Setup c;
    c.controllers.answer_words[0] = 255;
    std::vector<uint32_t> words;
    for (uint32_t i = 0; i < 4; ++i) words.insert(words.end(), {i == 3 ? kLast : 0, kAnswers + i * 0x400, 0x00002001});
    c.list(words);
    c.set(kByBlank, 1);
    c.bus.raise(kVBlankOut);
    c.bus.advance(3333333);                                        // four answers of 1023 bytes: 44 ms
    CHECK_EQ(c.count(kMapleVBlankOver), 0u);
    c.bus.raise(kVBlankOut);
    CHECK_EQ(c.count(kMapleVBlankOver), 1u);
    CHECK_EQ(c.count(kMapleDmaDone), 0u);
    c.bus.advance(10000000);
    CHECK_EQ(c.count(kMapleDmaDone), 1u);                          // and it was not begun once more
    CHECK_EQ(c.controllers.sent.size(), size_t(4));
}

// The gun has the wires for a whole picture. The list ends with the entry that gives them to it, followed by words that nobody cleared.
TEST_CASE(the_light_gun) {
    Setup c;
    c.controllers.answer_words[0] = 2;
    c.list({0, kAnswers, 0x00002001, kLast | kGun | 1u << 16, 0, 0});
    c.set(kStart, 1);
    c.bus.advance(1000000);
    CHECK(c.answered(kAnswers, 0, 2));
    CHECK_EQ(c.count(kMapleDmaDone), 0u);
    CHECK_EQ(c.get(kStart), 1u);
    CHECK((c.controllers.guns == std::vector<Controllers::Gun>{{1, true}}));
    c.bus.raise(kVBlankIn);
    CHECK_EQ(c.count(kMapleDmaDone), 0u);
    c.bus.raise(kVBlankOut);
    CHECK_EQ(c.count(kMapleDmaDone), 1u);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK((c.controllers.guns == std::vector<Controllers::Gun>{{1, true}, {1, false}}));
    c.bus.raise(kVBlankOut);
    CHECK_EQ(c.count(kMapleDmaDone), 1u);
}

TEST_CASE(outside_of_the_window) {
    Setup c;
    c.controllers.answer_words[0] = 4;
    c.set(kWindow, 0x61554047);                                    // 0x0C000000 to 0x0C7FFFFF
    c.list({0, 0x0C800000, 0x00002001, 0, 0x0C7FFFE0, 0x00002001, kLast, kAnswers, 0x00002001});
    c.set(kStart, 1);
    c.bus.advance(1000000);
    CHECK_EQ(c.word(0x0C800000), 0u);                              // the first answer is lost, with an error; the list goes on
    CHECK_EQ(c.get(0x6908), 1u << 8);
    CHECK(c.answered(0x0C7FFFE0, 0, 4));
    CHECK(c.answered(kAnswers, 0, 4));
    CHECK_EQ(c.count(kMapleDmaDone), 1u);
    CHECK_EQ(c.controllers.sent.size(), size_t(3));

    c.set(0x6908, 0xFFFFFFFF);
    c.controllers.answer_words[0] = 9;                             // 36 bytes, and there is room for 32
    c.list({kLast, 0x0C7FFFE0, 0x00002001});
    c.put(0x0C7FFFE0, {0x12345678});
    c.set(kStart, 1);
    c.bus.advance(1000000);
    CHECK_EQ(c.get(0x6908), 1u << 9);
    CHECK_EQ(c.word(0x0C7FFFE0), 0x12345678u);
    CHECK_EQ(c.count(kMapleDmaDone), 2u);

    c.set(0x6908, 0xFFFFFFFF);
    c.set(kList, 0x0C900000);                                      // the list itself: nothing is sent, and nothing ends
    c.put(0x0C900000, {kLast, kAnswers, 0x00002001});
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.advance(1000000);
    CHECK_EQ(c.get(0x6908), 1u << 8);
    CHECK_EQ(c.count(kMapleDmaDone), 2u);
    CHECK_EQ(c.controllers.sent.size(), size_t(4));

    c.set(kWindow, 0x1234007F);                                    // without the word that opens the register
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    c.set(kWindow, 0x6155007F);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 1u);
}

TEST_CASE(switched_off) {
    Setup c;
    c.controllers.answer_words[0] = 4;
    c.list({0, kAnswers, 0x00002001, kLast, kAnswers + 0x100, 0x00002001});
    c.set(kOn, 0);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.raise(kVBlankOut);
    CHECK_EQ(c.controllers.sent.size(), size_t(0));
    c.set(kOn, 1);
    c.set(kStart, 1);
    c.bus.advance(out(7) + in(19) + 100);                          // the first answer has come, the second frame is on its way
    CHECK_EQ(c.controllers.sent.size(), size_t(2));
    c.set(kOn, 0);
    CHECK_EQ(c.get(kStart), 0u);
    c.bus.advance(1000000);
    CHECK(c.answered(kAnswers, 0, 4));
    CHECK_EQ(c.word(kAnswers + 0x100), 0u);
    CHECK_EQ(c.count(kMapleDmaDone), 0u);
}

TEST_MAIN_BEGIN
RUN(a_question_and_an_answer);
RUN(a_list_with_patterns);
RUN(nobody_plugged_in);
RUN(the_other_order_of_bytes);
RUN(slower_and_faster);
RUN(started_by_the_vertical_blank);
RUN(longer_than_a_picture);
RUN(the_light_gun);
RUN(outside_of_the_window);
RUN(switched_off);
TEST_MAIN_END
