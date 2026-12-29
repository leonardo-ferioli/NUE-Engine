// An echo: who may be asked, and what is answered without asking. No packet leaves this machine; test_ping_system.cpp asks the system.
#include "check_text.hpp"
#include "nue_legacy/host_sockets/ping.hpp"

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

TEST_MAIN_BEGIN
    RUN(this_machine);
    RUN(limits);
TEST_MAIN_END
