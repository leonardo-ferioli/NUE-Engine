// The functions of guest.cpp that are written by hand.
#include "a64/scalar/run.hpp"

namespace a64_run {
namespace {

uint32_t g_spins, g_yields, g_number;
uint64_t g_register, g_written;

void calls(Guest& g) {
    CHECK_EQ(g.call("twice", 21), 42u);
    CHECK_EQ(g.call("fib", 20), 6765u);
    CHECK_EQ(g.call("even", 1000000), 1u);                              // a million calls in place of returns take no stack
    CHECK_EQ(g.call("even", 1000001), 0u);
    CHECK_EQ(g.call("hop", 1000000, g.at("hop")), 7u);
    CHECK_EQ(g.call("pick", 5, 0), 11u);
    CHECK_EQ(g.call("pick", 5, 1), 16u);
    CHECK_EQ(g.call("pick_last", 5, 1), 15u);
    // attention is looked at in calls through pointers
    g.host.yield = [](A64Context& c) { ++g_yields; c.attention = 0; };
    g.c.attention = 1;
    CHECK_EQ(g.call("fib", 10), 55u);
    CHECK_EQ(g_yields, 0u);
    CHECK_EQ(g.call("pick", 5, 0), 11u);
    CHECK_EQ(g_yields, 1u);
    // a number that is no function
    const auto stops = [&](uint64_t to) { try { a64_call<uint64_t>(g.c, g.at("hop"), 1, to); return A64Stop::Breakpoint; } catch (const Stopped& s) { CHECK_EQ(s.address, to); return s.why; } };
    CHECK(stops(g.base + 0x40) == A64Stop::NoFunction);
    CHECK(stops(g.at("twice") + 4) == A64Stop::NoFunction);
    CHECK(stops(g.at("twice") + 2) == A64Stop::BadCall);
}

void returns(Guest& g) {
    const uint64_t sp = g.c.x[31];
    CHECK_EQ(g.call("by_x9", 21), 43u);
    CHECK_EQ(g.call<int64_t>("sign", -5), -1);
    CHECK_EQ(g.call<int64_t>("sign", 5), 1);
    CHECK_EQ(g.call<int64_t>("sign", 0), 0);
    CHECK_EQ(g.c.x[31], sp);
}

void flags(Guest& g) {
    const uint64_t values[] = {0, 1, 2, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0x8000000000000001, ~0ull, ~0ull - 1, 0x123456789};
    for (const uint64_t a : values) for (const uint64_t b : values) {
        const int64_t x = int64_t(a), y = int64_t(b), difference = int64_t(a - b);
        const bool overflow = (x < y) != (difference < 0);
        const bool holds[14] = {a == b, a != b, a >= b, a < b, difference < 0, difference >= 0, overflow, !overflow, a > b, a <= b, x >= y, x < y, x > y, x <= y};
        uint64_t wanted = 0;
        for (uint32_t i = 0; i < 14; ++i) wanted |= uint64_t(holds[i]) << i;
        CHECK_EQ(g.call("conditions", a, b), wanted);
        CHECK_EQ(g.call("branches", a, b), wanted);
        const unsigned __int128 p = static_cast<unsigned __int128>(a) << 64 | b, q = static_cast<unsigned __int128>(b) << 64 | a, sum = p + q;
        CHECK_EQ(g.call("add128", uint64_t(p), uint64_t(p >> 64), uint64_t(q), uint64_t(q >> 64)), uint64_t(sum));
        CHECK_EQ(g.c.x[1], uint64_t(sum >> 64));
    }
    CHECK_EQ(g.call("bits", 0x8000000180000001), 4u);
    CHECK_EQ(g.call("bits", 0x8000000100000000), 2u);
    CHECK_EQ(g.call("bits", 0x7FFFFFFE7FFFFFFE), 0u);
}

// The same module at two addresses, one after the other: nothing of its text may know where it is.
void relocate(Guest& g) {
    const uint64_t first = g.base;
    for (const uint64_t base : {first, first + 0x10000000}) {
        if (base != first) {
            g.code.detach(guest_module);
            g.place(base);
        }
        CHECK_EQ(guest_image, base);
        CHECK_EQ(g.call("constant_value"), 0x1122334455667788u);
        CHECK_EQ(g.call("negative_value"), ~0ull - 1);
        CHECK_EQ(g.call("pointer_value"), g.at("twice"));               // read-only too, but the loader wrote it
        CHECK_EQ(g.call("through_pointer", 8), 16u);
        CHECK_EQ(g.call("own_address"), g.at("own_address"));
        CHECK_EQ(g.call("counter_address"), base + 0x90000);
        CHECK_EQ(g.call("count_up"), 1u + 1);
        CHECK_EQ(g.call("count_up"), 2u + 2);
        CHECK_EQ(g.call("literal"), 0x0123456789ABCDEFu);
        CHECK_EQ(g.call("pick", 5, 1), 16u);
        CHECK_EQ(g.call("fib", 10), 55u);
        // what the text took for a constant is not read from memory: a loader that changed it there would have had to say so
        const uint64_t other = 5;
        std::memcpy(reinterpret_cast<void*>(base + 0x81000), &other, 8);
        CHECK_EQ(g.call("constant_value"), 0x1122334455667788u);
    }
}

void system(Guest& g) {
    CHECK_EQ(g.call("thread", 0x1234567890), 0x1234567890u);
    CHECK_EQ(g.c.tpidr, 0x1234567890u);
    CHECK_EQ(g.call("flags", 0xFFFFFFFFA1234567), 0xA0000000u);
    CHECK_EQ(g.call("control", 0x07C00000), 0x07C00000u);
    CHECK_EQ(g.call("control", 0), 0u);
    CHECK_EQ(g.call("status", ~0ull), 0xF800009Fu);
    g.host.write_register = [](A64Context&, uint32_t which, uint64_t v) { g_register = which; g_written = v; };
    g.host.read_register = [](A64Context&, uint32_t which) -> uint64_t { return which == kCntfrqEl0 ? 19200000 : which == g_register ? g_written + 1 : 0; };
    g.host.ticks = [](A64Context&) -> uint64_t { return 77; };
    CHECK_EQ(g.call("other", 41), 42u);
    CHECK_EQ(g_register, 0xDE87u);
    CHECK_EQ(g.call("clock"), 77u);
    CHECK_EQ(g.c.x[1], 19200000u);
    CHECK_EQ(g.c.x[2], 77u);
    CHECK_EQ(g.call("caches"), 0x8444C004u);
    CHECK_EQ(g.c.x[1], 4u);

    g.host.spin = [](A64Context&, uint64_t) { ++g_spins; };             // yield, wfe, wfi let others run; sev and the barriers do not
    g.call("hints", 0);
    CHECK_EQ(g_spins, 3u);
    g.host.svc = [](A64Context&, uint32_t number) { g_number = number; };
    uint64_t word = 9;
    CHECK_EQ(g.call<uint32_t>("reservation", 0, &word), 1u);
    CHECK_EQ(word, 9u);
    CHECK_EQ(g_number, 5u);
    const auto stops = [&](const char* name) { try { g.call(name, 0); return Stopped{}; } catch (const Stopped& s) { return s; } };
    Stopped s = stops("breakpoint");
    CHECK(s.why == A64Stop::Breakpoint && s.address == g.at("breakpoint") && s.what == 0x1234);
    s = stops("undefined");
    CHECK(s.why == A64Stop::Undefined && s.address == g.at("undefined") && s.what == 0x10);
    s = stops("kernel_only");
    CHECK(s.why == A64Stop::Undefined && s.what == 0xD5087620);
}

}  // namespace

void hand_written(const std::filesystem::path& folder, const std::string& name) {
    static Guest g(folder);
    g.place(a64_cases::kImage);
    if (name == "calls") calls(g);
    else if (name == "returns") returns(g);
    else if (name == "flags") flags(g);
    else if (name == "relocate") relocate(g);
    else if (name == "system") system(g);
    else throw std::runtime_error("no case " + name);
}

}  // namespace a64_run
