// Addresses: text both ways, kinds, and how far each one is.
#include "nue_legacy/host_sockets/address.hpp"
#include "nue_test.h"

using namespace nue::legacy::host_sockets;

static Address address(const char* t) {
    Address a;
    if (!parse(t, a)) { ++nue_test::failures(); std::printf("  FAIL: \"%s\" is an address\n", t); }
    return a;
}

TEST_CASE(numbers) {
    const Address a = address("192.168.1.2");
    CHECK(!a.v6 && a.ipv4() == 0xC0A80102 && a.port == 0 && a == Address::ipv4(0xC0A80102));
    CHECK_STR(text(Address::ipv4(0x7F000001, 80)).c_str(), "127.0.0.1");
    CHECK_STR(text(address("0.0.0.0")).c_str(), "0.0.0.0");
    CHECK_STR(text(address("255.255.255.255")).c_str(), "255.255.255.255");
    Address kept = Address::ipv4(1, 2);
    for (const char* t : {"", "1", "1.2.3", "1.2.3.4.5", "1.2.3.", ".1.2.3", "1..2.3", "256.1.1.1", "1.2.3.1000", "01.2.3.4", "1.2.3.4 ", " 1.2.3.4", "0x7f.0.0.1", "1.2.3.4:80", "localhost", "1.2.3.-4", "+1.2.3.4"}) {
        if (parse(t, kept)) { CHECK(false); std::printf("  \"%s\" is no address\n", t); }
    }
    CHECK(kept == Address::ipv4(1, 2));
}

TEST_CASE(numbers_v6) {
    const struct { const char* from; const char* to; } same[] = {
        {"::", "::"}, {"::1", "::1"}, {"1::", "1::"}, {"2001:DB8:0:0:0:0:0:1", "2001:db8::1"}, {"2001:db8:0:1:1:1:1:1", "2001:db8:0:1:1:1:1:1"},      // one zero stays
        {"2001:0:0:1:0:0:0:1", "2001:0:0:1::1"}, {"2001:db8:0:0:1:0:0:1", "2001:db8::1:0:0:1"},                                                      // the longest run; of equals the first
        {"1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7:8"}, {"1:2:3:4:5:6:7::", "1:2:3:4:5:6:7:0"}, {"::2:3:4:5:6:7:8", "0:2:3:4:5:6:7:8"}, {"0001:002:03::", "1:2:3::"},
        {"::ffff:1.2.3.4", "::ffff:1.2.3.4"}, {"::ffff:102:304", "::ffff:1.2.3.4"}, {"64:ff9b::1.2.3.4", "64:ff9b::102:304"}, {"1:2:3:4:5:6:1.2.3.4", "1:2:3:4:5:6:102:304"},
        {"fe80::1%7", "fe80::1%7"}, {"fe80::abcd:0:0:1%4294967295", "fe80::abcd:0:0:1%4294967295"}};
    for (const auto& s : same) CHECK_STR(text(address(s.from)).c_str(), s.to);
    const Address a = address("102:304:506:708:90a:b0c:d0e:f10");
    for (int i = 0; i < 16; ++i) CHECK_EQ(int(a.bytes[size_t(i)]), i + 1);
    CHECK_EQ(address("fe80::1%7").scope, 7u);
    Address b;
    for (const char* t : {":", ":::", "1:", ":1", "1:2", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7:8:", "::1::", "1::2::3", "12345::", "g::", "::1.2.3", "::1.2.3.4:5", "1:2:3:4:5:6:7:1.2.3.4",
             "::1%", "::1%eth0", "::1%-1", "[::1]", "::1 ", "1:2:3:4::5:6:7:8:9", "1:2:3:4:5:6:7:8::"}) {
        if (parse(t, b)) { CHECK(false); std::printf("  \"%s\" is no address\n", t); }
    }
}

TEST_CASE(kinds) {
    CHECK(address("::ffff:1.2.3.4").is_mapped() && !address("::1.2.3.4").is_mapped() && !address("1.2.3.4").is_mapped());
    Address m = address("::ffff:1.2.3.4");
    m.port = 99;
    CHECK(m.unmapped() == Address::ipv4(0x01020304, 99) && address("fe80::1%3").unmapped() == address("fe80::1%3"));
    for (const char* t : {"0.0.0.0", "::", "::ffff:0.0.0.0"}) CHECK(address(t).is_any());
    for (const char* t : {"127.0.0.1", "127.255.255.254", "::1", "::ffff:127.0.0.1"}) CHECK(address(t).is_loopback());
    for (const char* t : {"224.0.0.1", "239.255.255.255", "ff02::1", "::ffff:224.0.0.1"}) CHECK(address(t).is_multicast());
    CHECK(address("255.255.255.255").is_broadcast() && !address("192.168.1.255").is_broadcast() && !address("ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff").is_broadcast());
    CHECK(!address("0.0.0.1").is_any() && !address("::1").is_any() && !address("128.0.0.1").is_loopback() && !address("::2").is_loopback() && !address("1::1").is_loopback());
    CHECK(!address("223.255.255.255").is_multicast() && !address("240.0.0.0").is_multicast() && !address("feff::").is_multicast());
}

TEST_CASE(distances) {
    const struct { const char* address; bool machine, local; } all[] = {
        {"127.0.0.1", true, true}, {"127.1.2.3", true, true}, {"0.0.0.0", true, true}, {"::1", true, true}, {"::", true, true},
        {"10.0.0.1", false, true}, {"11.0.0.1", false, false}, {"172.15.255.255", false, false}, {"172.16.0.1", false, true}, {"172.31.255.255", false, true}, {"172.32.0.1", false, false},
        {"192.168.1.1", false, true}, {"192.169.1.1", false, false}, {"169.254.0.1", false, true}, {"169.255.0.1", false, false}, {"100.64.0.1", false, false},
        {"224.0.0.251", false, true}, {"239.1.2.3", false, true}, {"240.0.0.1", false, false}, {"255.255.255.255", false, true}, {"8.8.8.8", false, false}, {"126.255.255.255", false, false},
        {"fe80::1", false, true}, {"febf::1", false, true}, {"fec0::1", false, false}, {"fc00::1", false, true}, {"fdff::1", false, true}, {"fe00::1", false, false}, {"ff02::1", false, true},
        {"2001:db8::1", false, false}, {"::2", false, false}, {"64:ff9b::7f00:1", false, false}};
    for (const auto& x : all) {
        Address a = address(x.address);
        for (int mapped = 0; mapped < (a.v6 ? 1 : 2); ++mapped) {
            if (mapped) a = address((std::string("::ffff:") + x.address).c_str());
            const bool right = reachable(a, Reach::Machine) == x.machine && reachable(a, Reach::LocalNetwork) == x.local && reachable(a, Reach::Internet);
            CHECK(right);
            if (!right) std::printf("  %s\n", text(a).c_str());
        }
    }
}

TEST_MAIN_BEGIN
    RUN(numbers);
    RUN(numbers_v6);
    RUN(kinds);
    RUN(distances);
TEST_MAIN_END
