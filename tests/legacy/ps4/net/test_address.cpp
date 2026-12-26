// Addresses: text both ways, and how far each is.
#include "nue_test.h"
#include "support/guest.hpp"
#include "module.hpp"
#include "address/address.hpp"

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::net;

TEST_CASE(text) {
    uint32_t a = 0;
    CHECK(parse("192.168.1.20", a) && text_of(a) == "192.168.1.20" && reach_needed(a) == Reach::LocalNetwork);
    CHECK(parse("127.0.0.1", a) && reach_needed(a) == Reach::Machine);
    CHECK(parse("8.8.4.4", a) && reach_needed(a) == Reach::Internet);
    CHECK(parse("172.32.0.1", a) && reach_needed(a) == Reach::Internet);
    for (const char* bad : {"", "1.2.3", "1.2.3.4.5", "1.2.3.256", "1.2.3.4 ", "a.b.c.d", "1..2.3"}) CHECK(!parse(bad, a));
    CHECK_EQ(uint32_t(net_error(kEAGAIN)), 0x80410123u);
}

TEST_MAIN_BEGIN
    add_network();
    RUN(text);
TEST_MAIN_END
