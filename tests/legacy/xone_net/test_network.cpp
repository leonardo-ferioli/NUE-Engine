// What is the layer's own and has no Windows to compare with: how far a title reaches, and many operations at once.
#include "address/address.hpp"
#include "guest.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_test.h"
#include "socket/socket.hpp"
#include "kernel/api.hpp"
#include "winsock/api.hpp"

#include <chrono>
#include <thread>
using namespace nue::legacy::xone;
namespace n = nue::legacy::xone::net;
namespace k = nue::legacy::xone::kernel;
using n::Address;

TEST_CASE(distances) {
    const struct { uint32_t address; bool machine, local; } v4[] = {{0x7F000001, true, true}, {0x7F010203, true, true}, {0, true, true}, {0x0A000001, false, true}, {0xAC100001, false, true}, {0xAC200001, false, false},
        {0xC0A80101, false, true}, {0xA9FE0001, false, true}, {0xE0000001, false, true}, {0xFFFFFFFF, false, true}, {0x08080808, false, false}};
    for (const auto& x : v4) {
        CHECK_EQ(n::reachable(Address::ipv4(x.address), n::Reach::Machine), x.machine);
        CHECK_EQ(n::reachable(Address::ipv4(x.address), n::Reach::LocalNetwork), x.local);
        CHECK(n::reachable(Address::ipv4(x.address), n::Reach::Internet));
        Address mapped = Address::any(n::kInet6);
        mapped.v6[10] = mapped.v6[11] = 0xFF;
        const uint32_t v = n::swap32(x.address);
        std::memcpy(mapped.v6 + 12, &v, 4);
        CHECK_EQ(n::reachable(mapped, n::Reach::Machine), x.machine);
        CHECK_EQ(n::reachable(mapped, n::Reach::LocalNetwork), x.local);
    }
    const struct { const char* address; bool machine, local; } v6[] = {{"::1", true, true}, {"::", true, true}, {"fe80::1", false, true}, {"fd00::1", false, true}, {"ff02::1", false, true}, {"2001:db8::1", false, false}};
    for (const auto& x : v6) {
        Address a = Address::any(n::kInet6);
        CHECK(n::parse_v6(x.address, a.v6, a.scope));
        CHECK_EQ(n::reachable(a, n::Reach::Machine), x.machine);
        CHECK_EQ(n::reachable(a, n::Reach::LocalNetwork), x.local);
    }
}

TEST_CASE(alone) {                                          // the default: a network where nobody is
    n::add_network({.host_name = "somebody"});
    n::WsaData data;
    CHECK_EQ(n::WSAStartup(0x0202, &data), 0);
    const uint64_t udp = n::socket(2, 2, 0), tcp = n::socket(2, 1, 0);
    Address far = Address::ipv4(0x08080808, 53);
    CHECK_EQ(n::sendto(udp, "x", 1, 0, &far, 16), -1);
    CHECK_EQ(n::WSAGetLastError(), 10051);
    CHECK_EQ(n::connect(tcp, &far, 16), -1);
    CHECK_EQ(n::WSAGetLastError(), 10051);
    const Address any = Address::any(2);
    CHECK_EQ(n::bind(udp, &any, 16), 0);
    Address told, real;
    int32_t size = 28;
    CHECK_EQ(n::getsockname(udp, &told, &size), 0);
    CHECK(told.is_any() && told.port);
    // Nobody outside this machine can reach it: for the host it is on the loopback network.
    n::host::Fd probe;
    CHECK_EQ(n::host::open(2, 2, 0, probe), 0);
    CHECK_EQ(n::host::bind(probe, Address::loopback(2)), 0);
    char byte = 7;
    const n::Buffer b{1, &byte};
    uint32_t sent = 0;
    Address to = Address::ipv4(0x7F000001, n::swap16(told.port));
    CHECK_EQ(n::host::send(probe, &b, 1, 0, &to, sent), 0);
    char got = 0;
    CHECK_EQ(n::recv(udp, &got, 1, 0), 1);
    CHECK_EQ(int(got), 7);
    n::host::close(probe);
    n::AddressInfo* list = nullptr;
    CHECK_EQ(n::getaddrinfo("example.com", "80", nullptr, &list), 11001);
    CHECK_EQ(n::getaddrinfo("somebody", "80", nullptr, &list), 0);
    CHECK(list && list->next && !list->next->next);
    n::freeaddrinfo(list);
    char name[32];
    CHECK_EQ(n::gethostname(name, 32), 0);
    CHECK_STR(name, "somebody");
    CHECK(n::gethostbyname("somebody") != nullptr);
    CHECK(n::gethostbyname("example.com") == nullptr);
    uint8_t group[8] = {239, 1, 2, 3};
    CHECK_EQ(n::setsockopt(udp, 0, 12, group, 8), 0);       // joins a group where nobody else is
    // Both families in one socket, with either way to write this machine
    const uint64_t six = n::socket(23, 2, 0);
    int32_t no = 0;
    CHECK_EQ(n::setsockopt(six, 41, 27, &no, 4), 0);
    const Address any6 = Address::any(23);
    CHECK_EQ(n::bind(six, &any6, 28), 0);
    size = 28;
    n::getsockname(six, &told, &size);
    to = Address::loopback(23);
    to.port = told.port;
    CHECK_EQ(n::sendto(six, "self", 4, 0, &to, 28), 4);
    char t[8];
    CHECK_EQ(n::recv(six, t, 8, 0), 4);
    n::closesocket(udp); n::closesocket(tcp); n::closesocket(six);
    CHECK_EQ(k::handle_count(), 0u);
}

// Eight sockets with sixteen receives each in one completion port, and as many threads that answer: what online games do.
struct Echo { k::Overlapped o{}; n::Buffer buffer{}; Address from; int32_t from_size = 28; uint64_t socket = 0; char data[64]; };
static uint64_t g_port;
static std::atomic<uint32_t> g_answered{0};
static uint32_t echo(X64Context&, void*) {
    for (;;) {
        uint32_t bytes; uint64_t key; void* which = nullptr;
        const int32_t r = k::GetQueuedCompletionStatus(g_port, &bytes, &key, &which, k::kInfinite);
        if (!which) return 0;
        if (!r) continue;
        auto* e = static_cast<Echo*>(which);
        n::sendto(e->socket, e->data, int32_t(bytes), 0, &e->from, e->from_size);
        g_answered.fetch_add(1);
        uint32_t flags = 0;
        e->from_size = 28;
        e->o = {};
        n::WSARecvFrom(e->socket, &e->buffer, 1, nullptr, &flags, &e->from, &e->from_size, &e->o, 0);
    }
}
TEST_CASE(many) {
    n::WsaData data;
    n::WSAStartup(0x0202, &data);
    constexpr int kSockets = 8, kReceives = 16, kThreads = 4, kRounds = 3000;
    g_port = k::CreateIoCompletionPort(k::kInvalidHandle, 0, 0, 0);
    uint64_t sockets[kSockets], threads[kThreads];
    std::vector<Echo> echoes(size_t(kSockets * kReceives));
    Address where[kSockets];
    for (int i = 0; i < kSockets; ++i) {
        sockets[i] = n::socket(2, 2, 0);
        const Address any = Address::loopback(2);
        n::bind(sockets[i], &any, 16);
        int32_t size = 28;
        n::getsockname(sockets[i], &where[i], &size);
        CHECK_EQ(k::CreateIoCompletionPort(sockets[i], g_port, uint64_t(i), 0), g_port);
        for (int r = 0; r < kReceives; ++r) {
            Echo& e = echoes[size_t(i * kReceives + r)];
            e.socket = sockets[i];
            e.buffer = {sizeof e.data, e.data};
            uint32_t flags = 0;
            CHECK_EQ(n::WSARecvFrom(e.socket, &e.buffer, 1, nullptr, &flags, &e.from, &e.from_size, &e.o, 0), -1);
        }
    }
    for (auto& t : threads) t = k::CreateThread(nullptr, 0, host<&echo>("echo"), 0, 0, nullptr);
    const uint64_t mine = n::socket(2, 2, 0);
    int32_t timeout = 2000;
    n::setsockopt(mine, 0xFFFF, 0x1006, &timeout, 4);
    uint32_t wrong = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kRounds; ++i) {
        n::sendto(mine, reinterpret_cast<const char*>(&i), 4, 0, &where[i % kSockets], 16);
        int back = -1;
        n::recv(mine, reinterpret_cast<char*>(&back), 4, 0);
        wrong += back != i;
    }
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / kRounds;
    std::printf("  there and back: %.1f us\n", us);
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(g_answered.load(), uint32_t(kRounds));
    for (int i = 0; i < kThreads; ++i) k::PostQueuedCompletionStatus(g_port, 0, 0, nullptr);
    k::WaitForMultipleObjects(kThreads, threads, 1, k::kInfinite);
    for (const uint64_t s : sockets) CHECK_EQ(n::closesocket(s), 0);        // the receives that wait are aborted
    uint32_t aborted = 0;
    for (;;) {
        uint32_t bytes; uint64_t key; void* which = nullptr;
        if (k::GetQueuedCompletionStatus(g_port, &bytes, &key, &which, 0) || !which) break;
        CHECK_EQ(k::last_error(), 995u);
        ++aborted;
    }
    CHECK_EQ(aborted, uint32_t(kSockets * kReceives));
    n::closesocket(mine);
    for (const uint64_t t : threads) k::CloseHandle(t);
    k::CloseHandle(g_port);
    CHECK_EQ(k::handle_count(), 0u);
}

TEST_MAIN_BEGIN
    configure({});
    add_builtin_libraries();
    RUN(distances);
    RUN(alone);
    RUN(many);
TEST_MAIN_END
