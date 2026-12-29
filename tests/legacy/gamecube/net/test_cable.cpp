// The cable against a Game Boy Advance that the test pretends to be.
#include "nue_legacy/gamecube/net/net.hpp"
#include "nue_test.h"

#include <algorithm>
#include <vector>

using namespace nue::legacy;
using namespace nue::legacy::gamecube;
using Bytes = std::vector<uint8_t>;

namespace {
// The four registers behind the link port that a cable touches, as README.md describes them.
struct Handheld final : JoyBus {
    bool on = true;
    uint32_t received = 0, sending = 0;                      // JOY_RECV, JOY_TRANS
    uint8_t status = 0, control = 0;                         // JOYSTAT, JOYCNT
    std::vector<Bytes> heard;
    uint32_t odd_answer = 0;                                 // so many bytes, whatever was asked

    uint32_t exchange(std::span<const uint8_t> command, std::span<uint8_t> reply) override {
        heard.emplace_back(command.begin(), command.end());
        if (!on) return 0;
        if (odd_answer) return odd_answer;
        switch (command[0]) {
        case 0xFF: control |= 1; [[fallthrough]];
        case 0x00: reply[0] = 0x00; reply[1] = 0x04; reply[2] = status; return 3;
        case 0x14:
            for (uint32_t i = 0; i < 4; ++i) reply[i] = uint8_t(sending >> 8 * i);
            reply[4] = status;
            status &= uint8_t(~0x08);
            control |= 4;
            return 5;
        case 0x15:
            received = 0;
            for (uint32_t i = 0; i < 4; ++i) received |= uint32_t(command[1 + i]) << 8 * i;
            status |= 0x02;
            control |= 2;
            reply[0] = status;
            return 1;
        default: return 0;
        }
    }
};
Bytes ask(dol::SiDevice& cable, const Bytes& command, size_t room = 128) {
    Bytes reply(room, 0xEE);
    const uint32_t n = cable.transfer(command, reply);
    CHECK(n <= room);
    CHECK(std::all_of(reply.begin() + std::ptrdiff_t(n), reply.end(), [](uint8_t b) { return b == 0xEE; }));
    reply.resize(n);
    return reply;
}
}  // namespace

TEST_CASE(commands) {
    Handheld gba;
    const auto cable = make_gba_cable(gba);
    gba.status = 0x30;
    CHECK(ask(*cable, {0xFF}) == (Bytes{0x00, 0x04, 0x30}));
    CHECK_EQ(gba.control, 1);
    CHECK(ask(*cable, {0x00}) == (Bytes{0x00, 0x04, 0x30}));

    CHECK(ask(*cable, {0x15, 0x78, 0x56, 0x34, 0x12}) == Bytes{0x32});
    CHECK_EQ(gba.received, 0x12345678u);
    gba.sending = 0xCAFEBABE;
    gba.status |= 0x08;
    CHECK(ask(*cable, {0x14}) == (Bytes{0xBE, 0xBA, 0xFE, 0xCA, 0x3A}));
    CHECK(ask(*cable, {0x00}) == (Bytes{0x00, 0x04, 0x32}));
    CHECK_EQ(gba.heard.size(), size_t(5));
}

TEST_CASE(what_does_not_fit) {
    Handheld gba;
    const auto cable = make_gba_cable(gba);
    CHECK(ask(*cable, {}).empty());
    CHECK(ask(*cable, {0x40, 0x03, 0x00}).empty());          // a controller's question
    CHECK(ask(*cable, {0x15, 1, 2}).empty());                // half a word
    CHECK(gba.heard.empty());
    CHECK(ask(*cable, {0x00, 1, 2, 3}).size() == 3);         // the console sends more than the command needs: only that is passed on
    CHECK(gba.heard.size() == 1 && gba.heard[0] == Bytes{0x00});
    CHECK(ask(*cable, {0x00}, 2) == (Bytes{0x00, 0x04}));    // and hears no more than it has room for
    gba.odd_answer = 200;
    CHECK_EQ(ask(*cable, {0x14}).size(), size_t(5));
}

TEST_CASE(nobody) {
    Handheld gba;
    gba.on = false;
    const auto cable = make_gba_cable(gba);
    CHECK(ask(*cable, {0x00}).empty());
    uint32_t high = 1, low = 2;
    CHECK(!cable->poll(0x00400300, high, low));              // that is a controller's question, too
    gba.on = true;
    CHECK(!cable->poll(0x00400300, high, low));
    CHECK_EQ(ask(*cable, {0x00}).size(), size_t(3));
}

TEST_CASE(how_long) {
    // A status: 40 us and a stop of 6.5, then 96 us and one of 14.
    CHECK_EQ(gba_cable_ticks(1, 3, 1000000000), 156500u);
    CHECK_EQ(gba_cable_ticks(5, 1, 1000000000), 252500u);
    CHECK_EQ(gba_cable_ticks(1, 5, 40500000), 8930u);        // 220.5 us
    CHECK_EQ(gba_cable_ticks(1, 0, 1000000000), 46500u);
}

TEST_MAIN_BEGIN
RUN(commands);
RUN(what_does_not_fit);
RUN(nobody);
RUN(how_long);
TEST_MAIN_END
