// The calling convention in both directions, the table of addresses, COM objects. The class Counter is the example of docs/LEGACY_XONE.md.
#include "guest.hpp"
#include "nue_legacy/xone/com.hpp"
#include "nue_test.h"

using namespace nue::legacy::xone;

static double g_seen[8];
static uint64_t mixed(int32_t a, double b, uint8_t c, float d, int64_t e, float f, const char* g, bool h) {
    g_seen[0] = a; g_seen[1] = b; g_seen[2] = c; g_seen[3] = d; g_seen[4] = double(e); g_seen[5] = f; g_seen[6] = double(std::strlen(g)); g_seen[7] = h;
    return 0xFEDCBA9876543210ull;
}
static float half(float x) { return x * 0.5f; }
static int32_t minus_one() { return -1; }
struct Point { float x, y; };
struct Big { uint64_t a, b, c; };
static Point swap_point(Point p) { return {p.y, p.x}; }
static uint64_t sum_big(Big b) { return b.a + b.b + b.c; }
static int32_t sum_ints(X64Context& c, const int32_t* count) {          // int sum(const int* count, ...)
    VarArgs args(c, 1);
    int32_t total = 0;
    for (int32_t i = 0; i < *count; ++i) total += args.get<int32_t>();
    return total + int32_t(args.get<double>());
}

TEST_CASE(addresses) {                                       // titles use the bits above the 48 of an address for themselves
    for (const size_t bytes : {size_t(8), size_t(100), size_t(5000), size_t(1) << 20}) {
        void* p = std::malloc(bytes);
        CHECK_EQ(reinterpret_cast<uint64_t>(p) >> 47, uint64_t(0));
        std::free(p);
    }
}

TEST_CASE(guest_calls_host) {
    X64Context& c = current();
    const uint64_t rsp = c.r[RSP];
    const uint64_t f = host<&mixed>("mixed");
    CHECK_EQ(f, host<&mixed>("mixed"));
    // mov / movsd / push as a compiler would
    c.r[RSP] -= 0x48;
    uint64_t* stack = reinterpret_cast<uint64_t*>(c.r[RSP]);
    c.r[RCX] = 0xAAAAAAAA00000000ull | uint32_t(-5);        // the upper half of a 32-bit argument is not defined
    c.v[1].d[0] = 2.25;
    c.r[R8] = 0xFFFFFFFFFFFFFF07ull;
    c.v[3].f[0] = 1.5f;
    stack[4] = uint64_t(-7);
    float six = 6.5f; std::memcpy(&stack[5], &six, 4);
    stack[6] = reinterpret_cast<uint64_t>("four");
    stack[7] = 0xFFFFFF01;
    guest::call(c, f);
    CHECK_EQ(c.r[RAX], 0xFEDCBA9876543210ull);
    c.r[RSP] += 0x48;
    CHECK_EQ(c.r[RSP], rsp);
    const double want[8] = {-5, 2.25, 7, 1.5, -7, 6.5, 4, 1};
    for (int i = 0; i < 8; ++i) CHECK_EQ(g_seen[i], want[i]);
    CHECK_STR(bridge::name_of(f), "mixed");
}

TEST_CASE(host_calls_guest) {
    X64Context& c = current();
    const uint64_t rsp = c.r[RSP];
    CHECK_EQ(call_guest<uint64_t>(c, host<&mixed>(), 3, 4.0, uint8_t(5), 6.0f, int64_t(-1) << 40, 8.0f, "abc", true), 0xFEDCBA9876543210ull);
    const double want[8] = {3, 4, 5, 6, -1099511627776.0, 8, 3, 1};
    for (int i = 0; i < 8; ++i) CHECK_EQ(g_seen[i], want[i]);
    CHECK_EQ(call_guest<float>(c, host<&half>("half"), 5.0f), 2.5f);
    CHECK_EQ(call_guest<int32_t>(c, host<&minus_one>("minus_one")), -1);
    CHECK_EQ(c.r[RAX], 0xFFFFFFFFull);                      // eax written: the upper half is zero, as the processor does
    const Point p = call_guest<Point>(c, host<&swap_point>("swap_point"), Point{1, 2});
    CHECK(p.x == 2 && p.y == 1);
    const Big big{1, 20, 300};
    CHECK_EQ(call_guest<uint64_t>(c, host<&sum_big>("sum_big"), &big), 321u);          // a larger structure travels as a pointer to a copy
    const int32_t count = 5;
    CHECK_EQ(call_guest<int32_t>(c, host<&sum_ints>("sum_ints"), &count, 1, 2, 3, 4, 5, 100.0), 115);
    CHECK_EQ(c.r[RSP], rsp);
    // Alignment that generated movaps relies on: rsp + 8 is a multiple of 16 at the entry of a function, from any depth.
    const uint64_t entry = guest::function<[](X64Context& g) { g.r[RAX] = g.r[RSP]; }>();
    CHECK_EQ((call_guest<uint64_t>(c, entry) + 8) % 16, 0u);
    c.r[RSP] -= 8;
    CHECK_EQ((call_guest<uint64_t>(c, entry, 1, 2, 3, 4, 5) + 8) % 16, 0u);
    c.r[RSP] += 8;
}

// ---- images
static int g_which;
template <int N> static void numbered(X64Context& c) { g_which = N; guest::ret(c); }
TEST_CASE(images) {
    static const X64Entry functions[] = {{0x10, numbered<1>}, {0x14, numbered<2>}, {0x15, numbered<3>}, {0x100, numbered<4>}, {0x7FF0, numbered<5>}};
    const uint64_t base = 0x700000000000ull;
    CHECK(bridge::add_image("test.exe", base, 0x10000, functions, 5));
    X64Context& c = current();
    for (int i = 0; i < 5; ++i) { g_which = 0; call_guest<void>(c, base + functions[i].rva); CHECK_EQ(g_which, i + 1); CHECK(bridge::find(base + functions[i].rva) == functions[i].function); }
    for (const uint32_t none : {0u, 0x11u, 0x13u, 0x16u, 0xFFu, 0x7FF1u, 0xFFFFu, 0x10000u}) CHECK(bridge::find(base + none) == nullptr);
    CHECK_STR(bridge::name_of(base + 0x20), "test.exe");
    static const X64Entry unsorted[] = {{0x20, numbered<1>}, {0x10, numbered<2>}};
    CHECK(!bridge::add_image("bad", base + 0x100000, 0x1000, unsorted, 2));
    bridge::remove_image(base);
    CHECK(bridge::find(base + 0x10) == nullptr);
}

// ---- COM
struct ICounter; struct INamed;
static int g_alive;
class Counter final : public Object<Counter, Interface<ICounter>, Interface<INamed>> {
public:
    static constexpr Guid kIids[] = {{0x11111111, 2, 3, {4, 5, 6, 7, 8, 9, 10, 11}}, {0x22222222, 2, 3, {4, 5, 6, 7, 8, 9, 10, 11}}};
    explicit Counter(int start) : value_(start) {
        Interface<ICounter>::vtable = xone_vtable();
        Interface<INamed>::vtable = nue::legacy::xone::vtable_named<Interface<INamed>, NUE_XONE_IUNKNOWN(Counter), &Counter::Name>("INamed");
        ++g_alive;
    }
    ~Counter() { --g_alive; }
    int32_t Add(int32_t n) { return value_ += n; }
    HResult Visit(X64Context& c, uint64_t callback, uint64_t user) { return call_guest<HResult>(c, callback, user, value_); }
    const char* Name() { return "counter"; }
private:
    static const uint64_t* xone_vtable() { return nue::legacy::xone::vtable_named<Interface<ICounter>, NUE_XONE_IUNKNOWN(Counter), &Counter::Add, &Counter::Visit>("ICounter"); }
    int32_t value_;
};
static HResult create_counter(int32_t start, void** out) { *out = make<Counter>(start)->guest(); return S_Ok; }

TEST_CASE(com_objects) {
    X64Context& c = current();
    void* counter = nullptr;
    CHECK_EQ(call_guest<HResult>(c, host<&create_counter>("create_counter"), 5, &counter), S_Ok);
    CHECK_EQ(call_method<int32_t>(c, counter, 3, 7), 12);
    void* named = nullptr;
    CHECK_EQ(query_interface(c, counter, Counter::kIids[1], &named), S_Ok);
    CHECK(named && named != counter);
    CHECK_STR(call_method<const char*>(c, named, 3), "counter");
    void *identity = nullptr, *again = nullptr, *none = &c;
    CHECK_EQ(query_interface(c, named, kIidUnknown, &identity), S_Ok);
    CHECK_EQ(query_interface(c, counter, kIidUnknown, &again), S_Ok);
    CHECK(identity == again && identity == counter);
    CHECK_EQ(query_interface(c, counter, Guid{1, 2, 3, {}}, &none), E_NoInterface);
    CHECK(none == nullptr);
    static int32_t seen;
    const uint64_t callback = guest::function<[](X64Context& g) { *reinterpret_cast<int32_t*>(g.r[RCX]) = int32_t(g.r[RDX]); g.r[RAX] = 1; }>();
    CHECK_EQ(call_method<HResult>(c, counter, 4, callback, &seen), S_False);
    CHECK_EQ(seen, 12);
    {
        GuestRef held = GuestRef::share(counter);
        for (int i = 0; i < 4; ++i) release(c, counter);    // the four references taken above
        CHECK_EQ(g_alive, 1);
        GuestRef copy = held;
        held.reset();
        CHECK_EQ(call_method<int32_t>(c, copy.get(), 3, 1), 13);
    }
    CHECK_EQ(g_alive, 0);
}

TEST_MAIN_BEGIN
    RUN(addresses);
    RUN(guest_calls_host);
    RUN(host_calls_guest);
    RUN(images);
    RUN(com_objects);
TEST_MAIN_END
