// What the system says of itself: its interfaces, the files where a Unix keeps its gateway and name servers, and its error numbers.
#include "loopback.hpp"
#include "system/adapters.hpp"
#include "system/platform.hpp"

using namespace loopback;

TEST_CASE(this_machine) {
    const auto all = interfaces();
    CHECK(!all.empty());
    bool found = false, others_over = false;
    for (const Interface& i : all) {
        std::printf("  %s: %s/%08x up %d gateway %s\n", i.name.c_str(), text(i.address).c_str(), i.mask, i.up, text(Address::ipv4(i.gateway)).c_str());
        CHECK(!i.name.empty() && !i.address.v6 && i.address.port == 0);
        found |= i.loopback && i.up && i.address.ipv4() == kHere && i.mask == 0xFF000000;
        CHECK(i.loopback || !i.address.is_loopback());
        others_over |= i.loopback;
        CHECK(i.loopback || !others_over);                  // the loopback comes last
    }
    CHECK(found);
    for (const Address& a : name_servers()) { std::printf("  name server %s\n", text(a).c_str()); CHECK(!a.is_any() && a.port == 0); }
}

TEST_CASE(order) {
    std::vector<Interface> all(5);
    all[0].name = "lo"; all[0].loopback = all[0].up = true;
    all[1].name = "down";
    all[2].name = "virtual"; all[2].up = true;
    all[3].name = "main"; all[3].up = true; all[3].gateway = 1;
    all[4].name = "second"; all[4].up = true; all[4].gateway = 2;
    host::sort_by_use(all);
    std::string names;
    for (const Interface& i : all) names += i.name + " ";
    CHECK_STR(names.c_str(), "main second virtual down lo ");
}

TEST_CASE(files) {
    // As a little-endian machine prints it, which all of ours are.
    const auto routes = host::default_routes(
        "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
        "eth0\t0000A8C0\t00000000\t0001\t0\t0\t100\t00FFFFFF\t0\t0\t0\n"
        "wlan0\t00000000\t0103A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n"
        "eth0\t00000000\t0101A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n"
        "eth1\t00000000\t0102A8C0\t0002\t0\t0\t1\t00000000\t0\t0\t0\n"               // not up
        "tun0\t00000000\t00000000\t0001\t0\t0\t50\t00000000\t0\t0\t0\n"               // a default route without a gateway
        "broken line\n");
    CHECK_EQ(routes.size(), size_t(2));
    if (routes.size() == 2) CHECK(routes[0].interface_name == "eth0" && routes[0].gateway == 0xC0A80101 && routes[1].interface_name == "wlan0" && routes[1].gateway == 0xC0A80301);
    CHECK(host::default_routes("").empty());
    const auto servers = host::name_servers_of("# nameserver 9.9.9.9\nsearch home\n\nnameserver 192.168.1.1\n  nameserver\t2001:db8::53  \nnameservers 1.1.1.1\nnameserver\nnameserver what\r\nnameserver 10.0.0.1");
    CHECK_EQ(servers.size(), size_t(3));
    if (servers.size() == 3) CHECK(text(servers[0]) == "192.168.1.1" && text(servers[1]) == "2001:db8::53" && text(servers[2]) == "10.0.0.1");
}

TEST_CASE(errors) {
    CHECK_STR(name(Error::None), "None");
    CHECK_STR(name(Error::NetworkUnreachable), "NetworkUnreachable");
    CHECK_STR(name(Error::NameTryAgain), "NameTryAgain");
    CHECK_STR(name(Error::Unknown), "Unknown");
    CHECK_STR(name(Error(1000)), "?");
    CHECK(host::error_from(0) == Error::None && host::error_from(987654) == Error::Unknown);
#if defined(_WIN32)
#define HOST(x) WSA##x
#else
#define HOST(x) x
    CHECK(host::error_from(EPIPE) == Error::ShutDown && host::error_from(EAGAIN) == Error::WouldBlock && host::error_from(ENODEV) == Error::AddressNotAvailable);
#endif
    const struct { int host; Error error; } all[] = {
        {HOST(EWOULDBLOCK), Error::WouldBlock}, {HOST(EINPROGRESS), Error::InProgress}, {HOST(EALREADY), Error::Already}, {HOST(EINTR), Error::Interrupted}, {HOST(EINVAL), Error::Invalid},
        {HOST(ENOTSOCK), Error::NotSocket}, {HOST(EDESTADDRREQ), Error::AddressRequired}, {HOST(EADDRINUSE), Error::AddressInUse}, {HOST(EADDRNOTAVAIL), Error::AddressNotAvailable},
        {HOST(EACCES), Error::Access}, {HOST(EMSGSIZE), Error::MessageSize}, {HOST(EPROTOTYPE), Error::Protocol}, {HOST(ENOPROTOOPT), Error::OptionNotSupported}, {HOST(EOPNOTSUPP), Error::NotSupported},
        {HOST(EAFNOSUPPORT), Error::FamilyNotSupported}, {HOST(ENETDOWN), Error::NetworkDown}, {HOST(ENETUNREACH), Error::NetworkUnreachable}, {HOST(EHOSTUNREACH), Error::HostUnreachable},
        {HOST(ECONNRESET), Error::ConnectionReset}, {HOST(ECONNABORTED), Error::ConnectionAborted}, {HOST(ECONNREFUSED), Error::ConnectionRefused}, {HOST(ENOTCONN), Error::NotConnected},
        {HOST(EISCONN), Error::IsConnected}, {HOST(ESHUTDOWN), Error::ShutDown}, {HOST(ETIMEDOUT), Error::TimedOut}, {HOST(ENOBUFS), Error::NoBuffers}, {HOST(EMFILE), Error::TooManyFiles}};
    for (const auto& x : all) {
        const Error e = host::error_from(x.host);
        CHECK(e == x.error);
        if (e != x.error) std::printf("  %d is %s\n", x.host, name(e));
    }
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(this_machine);
    RUN(order);
    RUN(files);
    RUN(errors);
TEST_MAIN_END
