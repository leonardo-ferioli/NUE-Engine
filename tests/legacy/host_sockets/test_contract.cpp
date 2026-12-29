// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/host_sockets/http.hpp"
#include "nue_legacy/host_sockets/ping.hpp"
#include "nue_legacy/host_sockets/resolver.hpp"
#include "nue_legacy/host_sockets/socket.hpp"
#include "nue_legacy/host_sockets/tls.hpp"
#include "nue_legacy/host_sockets/wake.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::host_sockets;

TEST_CASE(contract) {
    constexpr Address here = Address::ipv4(0x7F000001, 80);
    static_assert(here.bytes[0] == 127 && here.bytes[3] == 1 && here.ipv4() == 0x7F000001 && here.port == 80);
    CHECK(here == Address::ipv4(0x7F000001, 80) && !(here == Address::ipv4(0x7F000001)));
    CHECK(HttpRequest().method == "GET" && Url().path == "/" && TlsOptions().verify);
    CHECK_EQ(Poll{}.ready, 0u);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
