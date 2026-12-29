// An echo: who may be asked, and what is answered without asking. No packet leaves this machine; test_ping_system.cpp asks the system.
#include "check_text.hpp"
#include "nue_legacy/host_sockets/ping.hpp"
#include "ping/packet.hpp"

using namespace nue::legacy::host_sockets;

static Error asked(const char* to, Reach reach, size_t size = 4) {
    Address a;
    CHECK(parse(to, a));
    a.port = 7;
    const std::vector<uint8_t> data(size, uint8_t(0x5A));
    const auto p = ping(a, data, 1000, reach);
    CHECK(p->done() && p->wait(0));                         // each of these is known at once
    CHECK(p->result().from.port == 0 && (p->result().error == Error::None ? p->result().data == data : p->result().data.empty()));
    return p->result().error;
}

TEST_CASE(this_machine) {
    for (const char* t : {"127.0.0.1", "127.9.8.7", "0.0.0.0", "::ffff:127.0.0.1"}) for (const size_t size : {size_t(0), size_t(1), size_t(65500)}) CHECK(asked(t, Reach::Machine, size) == Error::None);
    CHECK(asked("127.0.0.1", Reach::Machine, 65501) == Error::MessageSize);
    CHECK_TEXT(text(ping(Address::ipv4(0), {}, 0, Reach::Machine)->result().from), "127.0.0.1");
}

TEST_CASE(limits) {
    for (const char* t : {"192.168.1.1", "10.0.0.1", "8.8.8.8", "224.0.0.1", "255.255.255.255"}) CHECK(asked(t, Reach::Machine) == Error::NetworkUnreachable);
    CHECK(asked("8.8.8.8", Reach::LocalNetwork) == Error::NetworkUnreachable);
    for (const char* t : {"224.0.0.1", "255.255.255.255", "239.1.2.3"}) CHECK(asked(t, Reach::LocalNetwork) == Error::Access && asked(t, Reach::Internet) == Error::Access);
    for (const char* t : {"::1", "::", "fe80::1", "2001:db8::1"}) CHECK(asked(t, Reach::Internet) == Error::FamilyNotSupported);
}

// What Linux and Apple's systems are given and give back, for a machine where they let nobody ask.
TEST_CASE(packets) {
    using Bytes = std::vector<uint8_t>;
    CHECK(host::echo_request(0x1234, 1, {}) == (Bytes{8, 0, 0xE5, 0xCA, 0x12, 0x34, 0, 1}));          // 0800 + 1234 + 0001 = 1A35, turned around
    const Bytes odd = {0xFF, 0xFF, 0x01};
    CHECK(host::echo_request(0xFFFF, 0xABCD, odd) == (Bytes{8, 0, 0x4B, 0x32, 0xFF, 0xFF, 0xAB, 0xCD, 0xFF, 0xFF, 0x01}));      // 0800 + FFFF + ABCD + FFFF + 0100 = 2B4CB; B4CB + 2 = B4CD, turned around
    Bytes answer = host::echo_request(7, 0x0102, odd), data;
    answer[0] = 0;
    CHECK(host::echo_answer(answer, 0x0102, data) && data == odd);
    CHECK(!host::echo_answer(answer, 0x0103, data) && !host::echo_answer(answer, 0x0201, data));       // of another question
    for (const uint8_t words : {uint8_t(5), uint8_t(15)}) {
        Bytes whole(size_t(words) * 4, uint8_t(0xEE));
        whole[0] = uint8_t(0x40 | words);
        whole.insert(whole.end(), answer.begin(), answer.end());
        data.clear();
        CHECK(host::echo_answer(whole, 0x0102, data) && data == odd);
        for (size_t n = 0; n < whole.size() - odd.size(); ++n) CHECK(!host::echo_answer({whole.data(), n}, 0x0102, data));
    }
    CHECK(host::echo_answer({answer.data(), 8}, 0x0102, data) && data.empty());
    answer[0] = 8;                                          // our own question, which the loopback of some systems shows too
    CHECK(!host::echo_answer(answer, 0x0102, data));
    answer[0] = 3;                                          // "unreachable"
    CHECK(!host::echo_answer(answer, 0x0102, data));
}

TEST_MAIN_BEGIN
    RUN(this_machine);
    RUN(limits);
    RUN(packets);
TEST_MAIN_END
