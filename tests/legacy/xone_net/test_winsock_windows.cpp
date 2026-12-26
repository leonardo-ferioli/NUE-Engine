// ws2_32 on the loopback network, against the real one: errors, connections, datagrams, select, events, overlapped operations, names and text.
#include "dll.hpp"
#include "nue_legacy/xone_net/network.hpp"

#include <algorithm>
using namespace both;

namespace {
struct OurSystem : Ours, Layer {};                          // the library and the kernel it works with
#if defined(_WIN32)
struct TheirSystem : Theirs, Real {};
#else
struct TheirSystem;
#endif
#define COMPARE_SYSTEMS(name) if (argc < 2 || !std::strcmp(argv[1], #name)) compare<OurSystem, TheirSystem>(#name, []<class S>(Log& log) { name<S>(log); })
struct In { uint16_t family = 2, port = 0; uint32_t address = 0; uint8_t zero[8] = {}; };
struct In6 { uint16_t family = 23, port = 0; uint32_t flow = 0; uint8_t address[16] = {}; uint32_t scope = 0; };
struct Set { uint32_t count = 0; uint64_t s[64]; Set(std::initializer_list<uint64_t> l) { for (uint64_t x : l) s[count++] = x; } };
struct Time { int32_t s, us; };
struct Wsabuf { uint32_t size; char* data; };
struct Info { int32_t flags, family, type, protocol; uint64_t size; char* canonical; void* address; Info* next; };
constexpr uint32_t kLoopback = 0x0100007F;
template <class T> void* p(T& v) { return const_cast<std::remove_const_t<T>*>(&v); }

template <class S> int error() { return S::template call<int>("WSAGetLastError"); }
template <class S> int check(int r) { return r < 0 ? -error<S>() : r; }        // what a call returned, or minus its error
template <class S> uint64_t make(int type, int family = 2) { return S::template call<uint64_t>("socket", family, type, 0); }
template <class S> int shut(uint64_t s) { return check<S>(S::template call<int>("closesocket", s)); }
template <class S> In name_of(uint64_t s, const char* f = "getsockname") { In a; int n = sizeof a; if (S::template call<int>(f, s, p(a), p(n))) a.family = uint16_t(error<S>()); return a; }
template <class S> uint64_t bound(int type) { const uint64_t s = make<S>(type); In a; a.address = kLoopback; S::template call<int>("bind", s, p(a), 16); return s; }
template <class S> int nonblocking(uint64_t s, uint32_t yes = 1) { return check<S>(S::template call<int>("ioctlsocket", s, 0x8004667Eu, p(yes))); }
template <class S> int send(uint64_t s, const char* t, int flags = 0) { return check<S>(S::template call<int>("send", s, t, int(std::strlen(t)), flags)); }
template <class S> int select(void* r, void* w, void* e, int ms) { Time t{ms / 1000, ms % 1000 * 1000}; return check<S>(S::template call<int>("select", 0, r, w, e, ms < 0 ? nullptr : p(t))); }
template <class S> struct Pair {                            // a connection
    uint64_t listener, a, b;
    Pair() {
        listener = bound<S>(1);
        S::template call<int>("listen", listener, 4);
        In to = name_of<S>(listener);
        a = make<S>(1);
        S::template call<int>("connect", a, p(to), 16);
        b = S::template call<uint64_t>("accept", listener, nullptr, nullptr);
    }
    ~Pair() { shut<S>(a); shut<S>(b); shut<S>(listener); }
};
template <class S> void start() { char data[408]; S::template call<int>("WSAStartup", 0x0202, p(data)); }
template <class S> std::string recv(uint64_t s, int room = 64, int flags = 0) {
    char t[256] = {};
    const int n = check<S>(S::template call<int>("recv", s, p(t), room, flags));
    return std::to_string(n) + ":" + (n > 0 ? std::string(t, size_t(n)) : "");
}
}  // namespace

template <class S> void starting(Log& log) {
    if constexpr (std::is_same_v<S, TheirSystem>) while (!S::template call<int>("WSACleanup")) {}        // the layer started the library too, for itself
    Line{log, "before: socket %d, error %d", int(make<S>(1)), error<S>()};
    Line{log, "cleanup %d", check<S>(S::template call<int>("WSACleanup"))};
    for (const int v : {0x0000, 0x0001, 0x0101, 0x0201, 0x0002, 0x0102, 0x0202, 0x0302, 0x0003, 0x0909}) {
        struct { uint16_t version, high, sockets, datagram; char* vendor; char description[257], status[129]; } d;
        std::memset(&d, 0xCC, sizeof d);
        const int r = S::template call<int>("WSAStartup", v, p(d));
        Line{log, "startup %04x: %d version %04x high %04x sockets %u datagram %u '%s' '%s'", v, r, d.version, d.high, d.sockets, d.datagram, d.description, d.status};
        if (!r) Line{log, "cleanup %d", check<S>(S::template call<int>("WSACleanup"))};
    }
    Line{log, "fault %d", S::template call<int>("WSAStartup", 0x0202, nullptr)};
    start<S>();
}

template <class S> void refusals(Log& log) {
    for (const int family : {0, 2, 23, 99}) for (const int type : {0, 1, 2, 7}) for (const int protocol : {0, 6, 17}) {
        const uint64_t s = S::template call<uint64_t>("socket", family, type, protocol);
        Line{log, "socket %d %d %d: %d", family, type, protocol, s == ~0ull ? error<S>() : 0};
        if (s != ~0ull) shut<S>(s);
    }
    const uint64_t tcp = make<S>(1), udp = make<S>(2);
    In a;
    a.address = kLoopback;
    int n = 16;
    char t[8];
    Line{log, "closed: %d", shut<S>(0x7FFFFFF0)};
    Line{log, "unbound names %u %u", name_of<S>(tcp).family, name_of<S>(udp).family};
    Line{log, "peer %u %u", name_of<S>(tcp, "getpeername").family, name_of<S>(udp, "getpeername").family};
    Line{log, "listen unbound %d, datagram %d", check<S>(S::template call<int>("listen", tcp, 1)), check<S>(S::template call<int>("listen", udp, 1))};
    Line{log, "send %d %d", send<S>(tcp, "x"), send<S>(udp, "x")};
    Line{log, "recv %s %s", recv<S>(tcp).c_str(), recv<S>(udp).c_str()};
    Line{log, "shutdown %d %d", check<S>(S::template call<int>("shutdown", tcp, 1)), check<S>(S::template call<int>("shutdown", udp, 1))};
    Line{log, "shutdown 9: %d", check<S>(S::template call<int>("shutdown", tcp, 9))};
    Line{log, "short address %d %d", check<S>(S::template call<int>("bind", tcp, p(a), 8)), check<S>(S::template call<int>("connect", tcp, p(a), 8))};
    a.family = 23;
    Line{log, "other family %d %d", check<S>(S::template call<int>("bind", tcp, p(a), 16)), check<S>(S::template call<int>("connect", tcp, p(a), 16))};
    a.family = 2;
    Line{log, "port 0: connect %d, sendto %d", check<S>(S::template call<int>("connect", tcp, p(a), 16)), check<S>(S::template call<int>("sendto", udp, "x", 1, 0, p(a), 16))};
    const uint64_t used = bound<S>(2), again = make<S>(2);
    a = name_of<S>(used);
    Line{log, "bind twice %d", check<S>(S::template call<int>("bind", used, p(a), 16))};
    Line{log, "same port %d", check<S>(S::template call<int>("bind", again, p(a), 16))};
    n = 4;
    Line{log, "small room %d", check<S>(S::template call<int>("getsockname", used, p(t), p(n)))};
    Line{log, "accept: not listening %d, datagram %d", int(S::template call<uint64_t>("accept", tcp, nullptr, nullptr) == ~0ull ? error<S>() : 0),
        int(S::template call<uint64_t>("accept", udp, nullptr, nullptr) == ~0ull ? error<S>() : 0)};
    uint32_t v = 0;
    Line{log, "ioctl %d", check<S>(S::template call<int>("ioctlsocket", tcp, 0x1234u, p(v)))};
    Line{log, "select of nothing %d", select<S>(nullptr, nullptr, nullptr, 0)};
    Set bad{0x7FFFFFF0};
    Line{log, "select of a bad one %d", select<S>(p(bad), nullptr, nullptr, 0)};
    shut<S>(tcp); shut<S>(udp); shut<S>(used); shut<S>(again);
}

template <class S> void connections(Log& log) {
    const uint64_t listener = make<S>(1);
    In any;
    Line{log, "bind %d listen %d", check<S>(S::template call<int>("bind", listener, p(any), 16)), check<S>(S::template call<int>("listen", listener, 5))};
    In here = name_of<S>(listener);
    Line{log, "any: %x, port %d", here.address, here.port != 0};
    here.address = kLoopback;
    const uint64_t a = make<S>(1);
    Line{log, "connect %d", check<S>(S::template call<int>("connect", a, p(here), 16))};
    Line{log, "again %d", check<S>(S::template call<int>("connect", a, p(here), 16))};
    In from;
    int n = 16;
    const uint64_t b = S::template call<uint64_t>("accept", listener, p(from), p(n));
    Line{log, "accept %d: size %d family %u from %x, port %d", b != ~0ull, n, from.family, from.address, from.port == name_of<S>(a).port};
    Line{log, "names %x %x, peers %d %d", name_of<S>(a).address, name_of<S>(b).address, name_of<S>(a, "getpeername").port == here.port, name_of<S>(b, "getpeername").port == from.port};
    Line{log, "send %d", send<S>(a, "hello world")};
    Line{log, "peek %s", recv<S>(b, 5, 2).c_str()};
    Line{log, "recv %s, then %s", recv<S>(b, 5).c_str(), recv<S>(b).c_str()};
    send<S>(b, "one");
    Script later{[](void* s) -> uint32_t { S::Sleep(30); send<S>(uint64_t(s), "two!"); return 0; }, reinterpret_cast<void*>(b)};
    uint64_t t = S::thread(&later);
    Line{log, "all of it %s", recv<S>(a, 7, 8).c_str()};
    S::WaitForSingleObject(t, INFINITE); S::CloseHandle(t);
    Line{log, "nothing of 0 %d", check<S>(S::template call<int>("send", a, "x", 0, 0))};
    nonblocking<S>(a);
    Line{log, "would block %s", recv<S>(a).c_str()};
    uint32_t waiting = 0;
    send<S>(b, "12345");
    Set r{a};
    Line{log, "select %d", select<S>(p(r), nullptr, nullptr, 2000)};
    Line{log, "waiting %d: %u", check<S>(S::template call<int>("ioctlsocket", a, 0x4004667Fu, p(waiting))), waiting};
    Line{log, "rest %s", recv<S>(a).c_str()};
    Line{log, "shutdown %d, send after it %d", check<S>(S::template call<int>("shutdown", b, 1)), send<S>(b, "x")};
    r = Set{a};
    Line{log, "select %d: end %s, again %s", select<S>(p(r), nullptr, nullptr, 2000), recv<S>(a).c_str(), recv<S>(a).c_str()};
    Line{log, "the other way %d %s", send<S>(a, "still"), recv<S>(b).c_str()};
    Line{log, "close %d %d", shut<S>(a), shut<S>(a)};
    Line{log, "end %s", recv<S>(b).c_str()};
    shut<S>(b);
    // refused
    const uint64_t c = make<S>(1), gone = bound<S>(1);
    In nobody = name_of<S>(gone);
    shut<S>(gone);
    Line{log, "refused %d", check<S>(S::template call<int>("connect", c, p(nobody), 16))};
    shut<S>(c); shut<S>(listener);
    const uint64_t d = make<S>(1);
    nonblocking<S>(d);
    Line{log, "refused, later: %d", check<S>(S::template call<int>("connect", d, p(nobody), 16))};
    Set w{d}, e{d}, rd{d};
    const int k = select<S>(p(rd), p(w), p(e), 5000);
    int why = 0;
    n = 4;
    S::template call<int>("getsockopt", d, 0xFFFF, 0x1007, p(why), p(n));
    Line{log, "select %d: read %u write %u except %u, error %d", k, rd.count, w.count, e.count, why};
    shut<S>(d);
}

template <class S> void big(Log& log) {                     // more than any buffer holds
    static constexpr int kBytes = 3000001;
    Pair<S> c;
    static uint32_t sum;
    Script reader{[](void* s) -> uint32_t {
        std::vector<char> v(70000);
        uint32_t h = 0, got = 0;
        for (;;) {
            const int n = S::template call<int>("recv", uint64_t(s), v.data(), int(v.size()), 0);
            if (n <= 0) break;
            for (int i = 0; i < n; ++i) h = h * 31 + uint8_t(v[size_t(i)]);
            got += uint32_t(n);
        }
        sum = h;
        return got;
    }, reinterpret_cast<void*>(c.b)};
    std::vector<char> v(kBytes);
    for (int i = 0; i < kBytes; ++i) v[size_t(i)] = char(i * 7 + i / 999);
    uint64_t t = S::thread(&reader);
    const int sent = S::template call<int>("send", c.a, v.data(), kBytes, 0);
    S::template call<int>("shutdown", c.a, 1);
    S::WaitForSingleObject(t, INFINITE);
    uint32_t got = 0;
    S::GetExitCodeThread(t, &got);
    S::CloseHandle(t);
    Line{log, "sent %d, received %u, %08x", sent, got, sum};
}

template <class S> void datagrams(Log& log) {
    const uint64_t a = bound<S>(2), b = bound<S>(2);
    In to = name_of<S>(b), from;
    int n = 16;
    char t[32] = {};
    Line{log, "sendto %d", check<S>(S::template call<int>("sendto", a, "datagram", 8, 0, p(to), 16))};
    Line{log, "recvfrom %d '%s' size %d, who %d", check<S>(S::template call<int>("recvfrom", b, p(t), 32, 0, p(from), p(n))), t, n, from.port == name_of<S>(a).port && from.address == kLoopback};
    S::template call<int>("sendto", a, "0123456789", 10, 0, p(to), 16);
    std::memset(t, 0, sizeof t);
    n = 16;
    from = {};
    Line{log, "cut %d '%s', who %d", check<S>(S::template call<int>("recvfrom", b, p(t), 4, 0, p(from), p(n))), t, from.port == name_of<S>(a).port};
    Line{log, "empty %d %s", check<S>(S::template call<int>("sendto", a, "", 0, 0, p(to), 16)), recv<S>(b).c_str()};
    const uint64_t c = make<S>(2);
    Line{log, "not bound: %d, then port %d address %x", check<S>(S::template call<int>("sendto", c, "x", 1, 0, p(to), 16)), name_of<S>(c).port != 0, name_of<S>(c).address};
    recv<S>(b);
    Line{log, "connect %d send %d %s", check<S>(S::template call<int>("connect", c, p(to), 16)), send<S>(c, "connected"), recv<S>(b).c_str()};
    Line{log, "peer %d", name_of<S>(c, "getpeername").port == to.port};
    S::template call<int>("sendto", a, "stranger", 8, 0, p(to = name_of<S>(c)), 16);         // c only hears its peer
    nonblocking<S>(c);
    S::Sleep(20);
    Line{log, "stranger %s", recv<S>(c).c_str()};
    int ms = 50;
    Line{log, "timeout %d: %s", check<S>(S::template call<int>("setsockopt", b, 0xFFFF, 0x1006, p(ms), 4)), recv<S>(b).c_str()};
    std::vector<char> large(65508);
    to = name_of<S>(b);
    Line{log, "too large %d", check<S>(S::template call<int>("sendto", a, large.data(), 65508, 0, p(to), 16))};
    shut<S>(a); shut<S>(b); shut<S>(c);
    // both families in one socket
    const uint64_t six = make<S>(2, 23), four = bound<S>(2);
    int no = 0;
    In6 any6;
    Line{log, "v6only %d bind %d", check<S>(S::template call<int>("setsockopt", six, 41, 27, p(no), 4)), check<S>(S::template call<int>("bind", six, p(any6), 28))};
    In6 me;
    n = 28;
    S::template call<int>("getsockname", six, p(me), p(n));
    Line{log, "name: size %d family %u port %d first %u last %u", n, me.family, me.port != 0, me.address[0], me.address[15]};
    In target;
    target.port = me.port;
    target.address = kLoopback;
    Line{log, "to it %d", check<S>(S::template call<int>("sendto", four, "from 4", 6, 0, p(target), 16))};
    In6 who;
    n = 28;
    std::memset(t, 0, sizeof t);
    Line{log, "got %d '%s': size %d, %02x%02x %u.%u.%u.%u port %d", check<S>(S::template call<int>("recvfrom", six, p(t), 32, 0, p(who), p(n))), t, n, who.address[10], who.address[11], who.address[12],
        who.address[13], who.address[14], who.address[15], who.port == name_of<S>(four).port};
    Line{log, "back %d %s", check<S>(S::template call<int>("sendto", six, "to 4", 4, 0, p(who), 28)), recv<S>(four).c_str()};
    shut<S>(six); shut<S>(four);
}

template <class S> void waiting(Log& log) {
    static uint64_t target;
    Pair<S> c;
    Set r{c.a, c.b}, w{c.a, c.b}, e{c.a};
    Line{log, "idle %d: %u %u %u", select<S>(p(r), p(w), p(e), 0), r.count, w.count, e.count};
    r = Set{c.a, c.b};
    Line{log, "nothing %d", select<S>(p(r), nullptr, nullptr, 20)};
    send<S>(c.a, "x");
    r = Set{c.a, c.b, c.listener};
    Line{log, "one %d: %d, isset %d %d", select<S>(p(r), nullptr, nullptr, 2000), r.s[0] == c.b, S::template call<int>("__WSAFDIsSet", c.b, p(r)), S::template call<int>("__WSAFDIsSet", c.a, p(r))};
    recv<S>(c.b);
    const uint64_t fresh = make<S>(1);
    r = Set{fresh}; w = Set{fresh}; e = Set{fresh};
    Line{log, "not connected %d", select<S>(p(r), p(w), p(e), 10)};
    shut<S>(fresh);
    struct Poll { uint64_t s; int16_t events, happened; } polls[] = {{c.a, 0x0110, 0}, {c.b, 0x0100, 0}, {~0ull, 0x0100, 0}};
    Line{log, "poll %d: %x %x %x", check<S>(S::template call<int>("WSAPoll", p(polls[0]), 3, 100)), polls[0].happened, polls[1].happened, polls[2].happened};
    send<S>(c.a, "y");
    Line{log, "poll %d: %x %x", check<S>(S::template call<int>("WSAPoll", p(polls[1]), 1, 2000)), polls[1].happened, 0};
    recv<S>(c.b);
    Line{log, "poll nothing %d", check<S>(S::template call<int>("WSAPoll", p(polls[1]), 1, 10))};
    // closed by another thread while a call waits
    Script closer{[](void*) -> uint32_t { S::Sleep(40); return uint32_t(shut<S>(target)); }, nullptr};
    target = bound<S>(2);
    uint64_t t = S::thread(&closer);
    Line{log, "closed while it waits: %s", recv<S>(target).c_str()};
    S::WaitForSingleObject(t, INFINITE); S::CloseHandle(t);
    target = bound<S>(1);
    S::template call<int>("listen", target, 1);
    t = S::thread(&closer);
    const uint64_t none = S::template call<uint64_t>("accept", target, nullptr, nullptr);
    Line{log, "accept %d: %d", none == ~0ull, error<S>()};
    S::WaitForSingleObject(t, INFINITE); S::CloseHandle(t);
}

template <class S> void events(Log& log) {
    struct Events { int32_t happened, errors[10]; };
    const uint64_t e = S::template call<uint64_t>("WSACreateEvent"), listener = bound<S>(1);
    const auto look = [&](const char* what, uint64_t s, int ms = 2000) {
        const uint32_t r = S::template call<uint32_t>("WSAWaitForMultipleEvents", 1, p(e), 0, ms, 0);
        Events v{};
        const int k = check<S>(S::template call<int>("WSAEnumNetworkEvents", s, e, p(v)));
        Line{log, "%s: wait %x, %d, happened %x, errors %d %d %d %d", what, r, k, v.happened, v.errors[0], v.errors[1], v.errors[4], v.errors[5]};
    };
    S::template call<int>("listen", listener, 4);
    Line{log, "select %d", check<S>(S::template call<int>("WSAEventSelect", listener, e, 8 | 32))};
    look("quiet", listener, 10);
    Line{log, "blocking again %d", nonblocking<S>(listener, 0)};
    In to = name_of<S>(listener);
    const uint64_t a = make<S>(1), ea = S::template call<uint64_t>("WSACreateEvent");
    Line{log, "connecting %d", check<S>(S::template call<int>("WSAEventSelect", a, ea, 1 | 2 | 16 | 32))};
    Line{log, "connect %d", check<S>(S::template call<int>("connect", a, p(to), 16))};
    look("a client", listener);
    const uint64_t b = S::template call<uint64_t>("accept", listener, nullptr, nullptr);
    Line{log, "accept %d", b != ~0ull};
    S::Sleep(50);
    {
        Events v{};
        const uint32_t r = S::template call<uint32_t>("WSAWaitForMultipleEvents", 1, p(ea), 0, 2000, 0);
        S::template call<int>("WSAEnumNetworkEvents", a, ea, p(v));
        Line{log, "connected: wait %x, happened %x, errors %d %d", r, v.happened, v.errors[1], v.errors[4]};
    }
    S::template call<int>("WSAEventSelect", b, 0, 0);
    Line{log, "b blocks again %d", nonblocking<S>(b, 0)};
    const auto look_a = [&](const char* what, int ms = 2000) {
        const uint32_t r = S::template call<uint32_t>("WSAWaitForMultipleEvents", 1, p(ea), 0, ms, 0);
        Events v{};
        S::template call<int>("WSAEnumNetworkEvents", a, ea, p(v));
        Line{log, "%s: wait %x, happened %x, errors %d %d", what, r, v.happened, v.errors[0], v.errors[5]};
    };
    look_a("nothing", 10);
    send<S>(b, "abcdef");
    look_a("data");
    look_a("told once", 10);
    Line{log, "some %s", recv<S>(a, 3).c_str()};
    look_a("more");
    Line{log, "rest %s", recv<S>(a, 30).c_str()};
    look_a("read", 10);
    shut<S>(b);
    look_a("closed");
    Line{log, "end %s", recv<S>(a).c_str()};
    look_a("closed once", 10);
    Line{log, "events %d %d %d", S::template call<int>("WSASetEvent", e), S::template call<int>("WSAResetEvent", e), S::template call<int>("WSACloseEvent", e)};
    Line{log, "no event %d %d", S::template call<int>("WSASetEvent", 0x7FFFFFF0), error<S>()};
    shut<S>(a); shut<S>(listener);
}

template <class S> void overlapped(Log& log) {
    struct Io { uint64_t internal = 0, high = 0; uint64_t offset = 0; uint64_t event = 0; };
    Pair<S> c;
    const uint64_t port = S::CreateIoCompletionPort(c.b, nullptr, 77, 0);
    Line{log, "port %d", port != 0};
    const auto next = [&](const char* what, Io* expected, int ms = 2000) {
        uint32_t bytes = 99;
        uint64_t key = 0;
        Io* which = nullptr;
        const uint32_t r = uint32_t(S::GetQueuedCompletionStatus(port, &bytes, &key, reinterpret_cast<void**>(&which), ms));
        const uint32_t e = r ? 0 : uint32_t(S::GetLastError());
        Line{log, "%s: %u error %u, bytes %u key %u, his %d", what, r, e, which ? bytes : 0, which ? unsigned(key) : 0, which == expected};
    };
    const auto outcome = [&](const char* what, uint64_t s, Io& io, int wait) {
        uint32_t bytes = 0, flags = 9;
        const int r = S::template call<int>("WSAGetOverlappedResult", s, p(io), p(bytes), wait, p(flags));
        Line{log, "%s: %d error %d, bytes %u flags %u", what, r, r ? 0 : error<S>(), r ? bytes : 0, r ? flags : 0};
    };
    char t[32] = {}, u[32] = {};
    Wsabuf split[2] = {{3, t}, {20, u}};
    Io one, two;
    uint32_t n = 0, flags = 0;
    Line{log, "recv %d", check<S>(S::template call<int>("WSARecv", c.b, p(split[0]), 2, p(n), p(flags), p(one), nullptr))};
    outcome("not yet", c.b, one, 0);
    next("nothing", nullptr, 10);
    send<S>(c.a, "abcdefgh");
    next("came", &one);
    Line{log, "'%s' '%s'", t, u};
    outcome("result", c.b, one, 0);
    send<S>(c.a, "ready");
    S::Sleep(20);
    std::memset(u, 0, sizeof u);
    Line{log, "at once %d", check<S>(S::template call<int>("WSARecv", c.b, p(split[1]), 1, p(n), p(flags), p(two), nullptr))};
    next("still told", &two);
    Wsabuf out{5, const_cast<char*>("tuvwx")};
    Line{log, "send %d, %u", check<S>(S::template call<int>("WSASend", c.b, p(out), 1, p(n), 0, p(one), nullptr)), n};
    next("sent", &one);
    Line{log, "there %s", recv<S>(c.a).c_str()};
    Line{log, "two waiting %d %d", check<S>(S::template call<int>("WSARecv", c.b, p(split[0]), 1, nullptr, p(flags), p(one), nullptr)),
        check<S>(S::template call<int>("WSARecv", c.b, p(split[1]), 1, nullptr, p(flags), p(two), nullptr))};
    send<S>(c.a, "ABCdef");
    next("first", &one);
    next("second", &two);
    Line{log, "'%s' '%s'", t, u};
    S::template call<int>("WSARecv", c.b, p(split[0]), 1, nullptr, p(flags), p(one), nullptr);
    S::template call<int>("shutdown", c.a, 1);
    next("end", &one);
    // an event; aborted by closing
    const uint64_t udp = bound<S>(2), other = bound<S>(2);
    Io io;
    io.event = S::template call<uint64_t>("WSACreateEvent");
    In from, to = name_of<S>(udp);
    int size = 16;
    Wsabuf small{4, t};
    std::memset(t, 0, sizeof t);
    Line{log, "recvfrom %d", check<S>(S::template call<int>("WSARecvFrom", udp, p(small), 1, p(n), p(flags), p(from), p(size), p(io), nullptr))};
    S::template call<int>("sendto", other, "four", 4, 0, p(to), 16);
    outcome("waited", udp, io, 1);
    Line{log, "'%s' who %d size %d", t, from.port == name_of<S>(other).port, size};
    S::template call<int>("WSARecvFrom", udp, p(small), 1, p(n), p(flags), p(from), p(size), p(io), nullptr);
    S::template call<int>("sendto", other, "too long", 8, 0, p(to), 16);
    outcome("cut", udp, io, 1);
    S::template call<int>("sendto", other, "too long", 8, 0, p(to), 16);
    S::Sleep(20);
    Line{log, "cut at once %d, event %u", check<S>(S::template call<int>("WSARecvFrom", udp, p(small), 1, p(n), p(flags), p(from), p(size), p(io), nullptr)), unsigned(S::WaitForSingleObject(io.event, 0))};
    S::CreateIoCompletionPort(udp, port, 5, 0);
    io.event = 0;
    Line{log, "pending %d", check<S>(S::template call<int>("WSARecvFrom", udp, p(small), 1, p(n), p(flags), p(from), p(size), p(io), nullptr))};
    shut<S>(udp);
    next("aborted", &io);
    shut<S>(other);
    S::CloseHandle(port);
}

template <class S> void options(Log& log) {
    const uint64_t tcp = make<S>(1), udp = make<S>(2), six = make<S>(2, 23);
    const auto get = [&](const char* what, uint64_t s, int level, int name, int room = 4) {
        int32_t v = 0, n = room;
        const int r = check<S>(S::template call<int>("getsockopt", s, level, name, p(v), p(n)));
        Line{log, "%s: %d, %d, size %d", what, r, r ? 0 : v, r ? 0 : n};
    };
    // What a buffer measures before anyone sets it is this Windows' own choice: 65536 on Windows 11, 131072 on Server 2025. The layer has to say 65536 everywhere.
    const auto first_size = [&](const char* what, uint64_t s, int name) {
        int32_t v = 0, n = 4;
        const int r = check<S>(S::template call<int>("getsockopt", s, 0xFFFF, name, p(v), p(n)));
        if constexpr (!std::is_same_v<S, OurSystem>) if (v == 131072) v = 65536;
        Line{log, "%s: %d, %d, size %d", what, r, r ? 0 : v, r ? 0 : n};
    };
    const auto set = [&](const char* what, uint64_t s, int level, int name, int32_t v, int room = 4) {
        Line{log, "set %s: %d", what, check<S>(S::template call<int>("setsockopt", s, level, name, p(v), room))};
        get(what, s, level, name, room);
    };
    get("type", tcp, 0xFFFF, 0x1008); get("type", udp, 0xFFFF, 0x1008); get("error", tcp, 0xFFFF, 0x1007); get("listens", tcp, 0xFFFF, 2);
    first_size("send buffer", udp, 0x1001); first_size("receive buffer", udp, 0x1002);
    get("receive timeout", tcp, 0xFFFF, 0x1006); get("largest", udp, 0xFFFF, 0x2003); get("largest", tcp, 0xFFFF, 0x2003);
    set("receive buffer", udp, 0xFFFF, 0x1002, 100000);
    set("send buffer", tcp, 0xFFFF, 0x1001, 30000);
    set("receive timeout", tcp, 0xFFFF, 0x1006, 1500);
    set("broadcast", udp, 0xFFFF, 0x20, 1);
    set("broadcast", tcp, 0xFFFF, 0x20, 1);
    set("reuse", udp, 0xFFFF, 4, 1);
    set("keep alive", tcp, 0xFFFF, 8, 1);
    set("no delay", tcp, 6, 1, 1);
    set("linger", tcp, 0xFFFF, 0x80, 5 << 16 | 1);
    set("don't linger", tcp, 0xFFFF, ~0x80, 1);
    set("v6 only", six, 41, 27, 0);
    set("ttl", udp, 0, 4, 33);
    set("nonsense", udp, 0xFFFF, 0x7777, 1);
    shut<S>(tcp); shut<S>(udp); shut<S>(six);
}

template <class S> void names(Log& log) {
    const auto look = [&](const char* node, const char* service, int flags, int family, int type, int protocol = 0) {
        Info hints{flags, family, type, protocol, 0, nullptr, nullptr, nullptr}, *list = nullptr;
        const int r = S::template call<int>("getaddrinfo", node, service, p(hints), p(list));
        Line{log, "%s %s %x %d %d %d: %d", node ? node : "-", service ? service : "-", flags, family, type, protocol, r};
        for (Info* i = list; i && !r; i = i->next) {
            char host[80] = {}, port[20] = {};
            const int k = S::template call<int>("getnameinfo", i->address, int(i->size), p(host), 80, p(port), 20, 2 | 8);
            Line{log, "  %d %d %d size %u '%s': %d %s %s", i->family, i->type, i->protocol, unsigned(i->size), i->canonical ? i->canonical : "-", k, host, port};
        }
        if (!r) S::template call<void>("freeaddrinfo", list);
    };
    look("127.0.0.1", "80", 0, 0, 1); look("127.0.0.1", nullptr, 0, 0, 0); look("10.1.2.3", "3074", 4, 2, 2, 17); look("::1", "80", 4, 0, 1); look("::1", "80", 4, 2, 1); look("1.2.3.4", "1", 0, 23, 1);
    look("localhost", "5", 0, 2, 1); look("localhost", "5", 0, 0, 1); look("not-a-number", "5", 4, 0, 1); look(nullptr, "80", 1, 0, 1); look(nullptr, "80", 0, 2, 1); look(nullptr, nullptr, 0, 0, 1);
    look("fe80::1%7", "80", 4, 0, 1); look("127.0.0.1", "http", 0, 2, 1); look("127.0.0.1", "http", 8, 2, 1); look("127.0.0.1", "nonsense", 0, 2, 1); look("127.0.0.1", "80", 0, 99, 1);
    look("127.0.0.1", "80", 0, 2, 99); look("1.2", "80", 0, 2, 1);
    const char* no_name = nullptr;
    look(no_name, "80", 2, 2, 1);
    In a;
    a.address = 0x04030201; a.port = 0x5000;
    char host[80] = {}, port[20] = {};
    Line{log, "small %d", S::template call<int>("getnameinfo", p(a), 16, p(host), 4, nullptr, 0, 2)};
    Line{log, "nothing asked %d", S::template call<int>("getnameinfo", p(a), 16, nullptr, 0, nullptr, 0, 0)};
    Line{log, "service %d %s", S::template call<int>("getnameinfo", p(a), 16, nullptr, 0, p(port), 20, 0), port};
    Line{log, "short %d", S::template call<int>("getnameinfo", p(a), 8, p(host), 80, nullptr, 0, 2)};
}

template <class S> void text(Log& log) {
    for (const char* t : {"1.2.3.4", "255.255.255.255", "0", "127.1", "10.1.300", "1.2.65535", "0x7f.1", "0x7f000001", "017.1.1.1", "1.2.3.256", "1.2.3.4.5", "", " ", "a", "1.2.3.", "1..2", "4294967295", "4294967296",
                          "1.2.3.4 x", "1.2.3.4x", "08.1.1.1", "0x", "1.16777216", "1.16777215"}) {
        uint32_t v = 0;
        const int k = S::template call<int>("inet_pton", 2, t, p(v));
        Line{log, "'%s': %08x, %d %08x", t, S::template call<uint32_t>("inet_addr", t), k, k == 1 ? v : 0};
    }
    for (const char* t : {"::", "::1", "1::", "1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9", "fe80::1", "::ffff:1.2.3.4", "::1.2.3.4", "1:2:3:4:5:6:1.2.3.4", "1::2::3", "12345::", "::g", "1:", ":1", ":::", "ABCD::ef",
                          "1:0:0:2:0:0:0:3", "0:0:1::", "1:2:3:4:5:6:7::", "::2:3:4:5:6:7:8", "::5efe:1.2.3.4", "64:ff9b::1.2.3.4", "::ffff:0:1.2.3.4", "::0:1:2:3", "0:0:0:0:0:0:0:5", "1:0:2:0:3:0:4:0"}) {
        uint8_t v[16] = {};
        char back[64] = {};
        const int k = S::template call<int>("inet_pton", 23, t, p(v));
        const char* r = k == 1 ? S::template call<const char*>("inet_ntop", 23, p(v), p(back), 64) : nullptr;
        Line{log, "'%s': %d %s", t, k, r ? back : "-"};
    }
    char room[8];
    const uint32_t v = 0x04030201;
    Line{log, "ntoa %s", S::template call<const char*>("inet_ntoa", v)};
    Line{log, "room %d %d", S::template call<const char*>("inet_ntop", 2, p(v), p(room), 7) != nullptr, error<S>()};
    Line{log, "room %d", S::template call<const char*>("inet_ntop", 2, p(v), p(room), 8) != nullptr};
    Line{log, "order %x %x %x %x", S::template call<uint32_t>("htonl", 0x12345678u), S::template call<uint32_t>("ntohl", 0x12345678u), S::template call<uint16_t>("htons", 0x1234), S::template call<uint16_t>("ntohs", 0x1234)};
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    configure({});
    nue::legacy::xone::net::add_network();
    if (!open_library("ws2_32.dll")) return 77;
    COMPARE_SYSTEMS(starting);
#if defined(_WIN32)
    start<TheirSystem>();
#endif
    start<OurSystem>();
    COMPARE_SYSTEMS(refusals);
    COMPARE_SYSTEMS(connections);
    COMPARE_SYSTEMS(big);
    COMPARE_SYSTEMS(datagrams);
    COMPARE_SYSTEMS(waiting);
    COMPARE_SYSTEMS(events);
    COMPARE_SYSTEMS(overlapped);
    COMPARE_SYSTEMS(options);
    COMPARE_SYSTEMS(names);
    COMPARE_SYSTEMS(text);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
