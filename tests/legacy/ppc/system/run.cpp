// Special registers, the machine state, the time base, system calls, traps, barriers and cache instructions as recompiled code: what lies in the context, and what
// the bridge is asked with which numbers. No function here touches memory, so the memory it gets is a null pointer.
#include "guest.h"
#include "integer/reference.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"
#include "system/list.hpp"

#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr bool kCell = std::is_same_v<PPCContext, PPCContextCell>;
constexpr uint64_t kTime = 0x1234567889ABCDEFull;
constexpr uint32_t kAnswer = 0xF1234567;

Program g_program;
PPCFunctionTable* g_table;

struct Asked {
    std::string what;
    uint32_t number = 0, value = 0;
};
std::vector<Asked> g_asked;                                             // the hooks that were called
struct Stopped : std::runtime_error { using std::runtime_error::runtime_error; };

PPCHooks<PPCContext> hooks() {
    PPCHooks<PPCContext> h = PPCHooks<PPCContext>::defaults();
    h.syscall = [](PPCContext& c, uint8_t*) { g_asked.push_back({"syscall", c.r11.u32, c.r3.u32}); c.r3.u64 = 0x55; };
    h.timebase = [](PPCContext&) { return kTime; };
    h.mfspr = [](PPCContext&, uint32_t n) { g_asked.push_back({"mfspr", n, 0}); return kAnswer; };
    h.mtspr = [](PPCContext&, uint32_t n, uint32_t v) { g_asked.push_back({"mtspr", n, v}); };
    h.msr_changed = [](PPCContext& c, uint8_t*, uint32_t old) { g_asked.push_back({"msr", old, c.msr}); };
    h.rfi = [](PPCContext&, uint8_t*) { g_asked.push_back({"rfi", 0, 0}); };
    h.trap = [](PPCContext&, uint32_t address) { g_asked.push_back({"trap", address, 0}); };
    h.stop = [](PPCContext&, PPCStop why, uint32_t address, const char* what) {
        g_asked.push_back({"stop", address, uint32_t(why)});
        throw Stopped(what);
    };
    return h;
}
bool asked(const char* what, uint32_t number, uint32_t value) { return g_asked.size() == 1 && g_asked[0].what == what && g_asked[0].number == number && g_asked[0].value == value; }

uint32_t function(const std::string& name) {
    for (const FunctionSeed& f : g_program.functions) if (f.name == name) return f.address;
    std::printf("  the guest has no function %s\n", name.c_str());
    CHECK(false);
    return 0;
}

struct Guest {
    const PPCHooks<PPCContext> own = hooks();
    PPCContext c;
    Guest() { ppc_clear(c, *g_table, own); }
    void call(const std::string& name) { call(function(name)); }
    void call(uint32_t address) { g_asked.clear(); ppc_call(c, static_cast<uint8_t*>(nullptr), address); }
};

// Where a special register has to be in the context; null: with the bridge.
[[maybe_unused]] uint32_t* field(PPCContextCell& c, uint32_t n) { return n == 256 ? &c.vrsave : nullptr; }
[[maybe_unused]] uint32_t* field(PPCContext750& c, uint32_t n) {
    switch (n) {
        case 26: return &c.srr0;
        case 27: return &c.srr1;
        case 272: case 273: case 274: case 275: return &c.sprg[n - 272];
        case 912: case 913: case 914: case 915: case 916: case 917: case 918: case 919: return &c.gqr[n - 912];
        case 896: case 897: case 898: case 899: case 900: case 901: case 902: case 903: return guest_module.cpu == Cpu::Espresso ? &c.gqr[n - 896] : nullptr;
        case 920: return &c.hid2;
        default: return nullptr;
    }
}

TEST_CASE(special_registers) {
    Guest g;
    uint32_t value = 0x80000001;
    for (const uint32_t n : kSpecial) {
        value = value * 5 + n;
        uint32_t* const at = field(g.c, n);
        g.c.r3.u64 = uint64_t(0xEEEEEEEE) << 32 | value;
        g.call("mtspr " + std::to_string(n));
        CHECK(at ? *at == value && g_asked.empty() : asked("mtspr", n, value));
        g.c.r3.u64 = ~uint64_t(0);
        g.call("mfspr " + std::to_string(n));
        CHECK(at ? g_asked.empty() : asked("mfspr", n, 0));
        CHECK_EQ(g.c.r3.u64, uint64_t(at ? value : kAnswer));
    }
}
TEST_CASE(xer_lr_ctr) {
    Guest g;
    g.c.r3.u64 = 0xFFFFFFFF;
    g.call("mtspr 1");
    CHECK(g.c.xer.so == 1 && g.c.xer.ov == 1 && g.c.xer.ca == 1 && g.c.xer.count == 0x7F);
    g.call("mfspr 1");
    CHECK_EQ(g.c.r3.u64, uint64_t(0xE000007F));                         // what lies between is not kept
    g.c.r3.u64 = 0x2000002B;
    g.call("mtspr 1");
    CHECK(g.c.xer.so == 0 && g.c.xer.ov == 0 && g.c.xer.ca == 1 && g.c.xer.count == 0x2B);
    for (const char* n : {"8", "9"}) {
        g.c.r3.u64 = 0x1234567880004000ull;
        g.call(std::string("mtspr ") + n);
        g.c.r3.u64 = 0;
        g.call(std::string("mfspr ") + n);
        if (kCell) CHECK_EQ(g.c.r3.u64, 0x1234567880004000ull);         // all 64 bits
        else CHECK_EQ(g.c.r3.u32, 0x80004000u);
    }
    CHECK_EQ(uint32_t(g.c.lr), 0x80004000u);
    CHECK_EQ(g.c.ctr.u32, 0x80004000u);
}
TEST_CASE(time_base) {
    Guest g;
    for (const char* name : {"mftb 268", "mfspr 268"}) { g.call(name); CHECK_EQ(g.c.r3.u64, kCell ? kTime : kTime & 0xFFFFFFFFu); }
    for (const char* name : {"mftb 269", "mfspr 269"}) { g.call(name); CHECK_EQ(g.c.r3.u64, kTime >> 32); }
    CHECK(g_asked.empty());
}
TEST_CASE(machine_state) {
    Guest g;
    g.c.msr = 0x9032;
    g.call("mfmsr");
    CHECK_EQ(g.c.r3.u64, uint64_t(0x9032));
    g.c.r3.u64 = 0x1032;                                                // OSDisableInterrupts: EE goes
    g.call("mtmsr");
    CHECK(asked("msr", 0x9032, 0x1032));
    CHECK_EQ(g.c.msr, 0x1032u);
    if (kCell) {
        g.c.r3.u64 = 0x9030;
        g.call("mtmsrd");
        CHECK(asked("msr", 0x1032, 0x9030));
        g.c.r3.u64 = 0x2;
        g.call("mtmsrd 1");                                             // with L: EE and RI only
        CHECK(asked("msr", 0x9030, 0x1032));
        g.c.r3.u64 = 0xFFFFFFFF;
        g.call("mtmsrd 1");
        CHECK(asked("msr", 0x1032, 0x9032));
    }
}
TEST_CASE(calls_out) {
    Guest g;
    g.c.r11.u64 = 403;
    g.c.r3.u64 = 9;
    g.call("sc");
    CHECK(asked("syscall", 403, 9));
    CHECK_EQ(g.c.r3.u32, 0x56u);                                        // the hook's result, and the instruction after it
    g.c.r3.u64 = 7;
    g.call("rfi");
    CHECK(asked("rfi", 0, 0));
    CHECK_EQ(g.c.r3.u32, 7u);                                           // nothing after it runs
}
// They leave every register alone, and, with a null pointer for memory, there is no other thing they could do.
TEST_CASE(nothing_to_do) {
    Guest g;
    for (int n = 0; n < 32; ++n) g.c.r[n].u64 = uint64_t(n) * 0x123456789ull;
    for (const char* name : {"barriers", "caches"}) {
        g.call(name);
        CHECK(g_asked.empty());
        bool as_before = true;
        for (int n = 0; n < 32; ++n) as_before &= g.c.r[n].u64 == uint64_t(n) * 0x123456789ull;
        CHECK(as_before);
    }
}

// Whether a trap happens, by the definition: TO names the outcomes of a signed and of an unsigned comparison.
bool traps(uint32_t to, uint64_t a, uint64_t b, uint32_t width) {
    const int s = order(a, b, width, true), u = order(a, b, width, false);
    return ((to & 16) && s < 0) || ((to & 8) && s > 0) || ((to & 4) && s == 0) || ((to & 2) && u < 0) || ((to & 1) && u > 0);
}
void check_trap(Guest& g, const std::string& name, uint32_t at, bool expected) {
    g.call(at);
    ++nue_test::checks();
    if (expected ? asked("trap", at, 0) : g_asked.empty()) return;
    ++nue_test::failures();
    std::printf("  FAIL %s with %llx and %llx: %s\n", name.c_str(), (unsigned long long)g.c.r4.u64, (unsigned long long)g.c.r5.u64, expected ? "no trap" : "a trap");
}
TEST_CASE(all_traps) {
    Guest g;
    constexpr uint64_t kValues[] = {0, 1, 7, 0xFFFFFFFB, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFF8000, 0xFFFFFFFFFFFFFFFBull, 0xFFFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFF8000ull, 0x8000000000000000ull,
        0x7FFFFFFFFFFFFFFFull, 0x100000007ull, 0xFFFFFFFF00000007ull};
    for (uint32_t to = 0; to < 32; ++to) {
        for (const bool wide : {false, true}) {
            if (wide && !kCell) continue;
            const uint32_t width = wide ? 64 : 32;
            const std::string name = std::string(wide ? "td" : "tw"), n = " " + std::to_string(to);
            const uint32_t with_register = function(name + n);
            for (const uint64_t a : kValues)
                for (const uint64_t b : kValues) {
                    g.c.r4.u64 = a;
                    g.c.r5.u64 = b;
                    check_trap(g, name + n, with_register, traps(to, a, b, width));
                }
            for (const int32_t v : kTrapImmediates) {
                const std::string full = name + "i" + n + " " + std::to_string(v);
                const uint32_t with_immediate = function(full);
                for (const uint64_t a : kValues) { g.c.r4.u64 = a; check_trap(g, full, with_immediate, traps(to, a, uint64_t(int64_t(v)), width)); }
            }
        }
    }
}

TEST_CASE(stops) {
    Guest g;
    int seen = 0;
    for (const FunctionSeed& f : g_program.functions) {
        if (f.name.rfind("stop ", 0) != 0) continue;
        std::string what;
        try { g.call(f.address); } catch (const Stopped& s) { what = s.what(); }
        CHECK(asked("stop", f.address, uint32_t(PPCStop::Unimplemented)));
        const std::string mnemonic = f.name.substr(5);
        CHECK(what.compare(0, mnemonic.size(), mnemonic) == 0 && (what.size() == mnemonic.size() || what[mnemonic.size()] == ' '));
        ++seen;
    }
    CHECK_EQ(seen, kCell ? 13 : 8);
}
}  // namespace

int main(int argc, char** argv) {
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", g_program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    PPCFunctionTable table(ppc_miss(static_cast<PPCContext*>(nullptr)));
    ppc_add_module(table, guest_module);
    g_table = &table;
    RUN(special_registers);
    RUN(xer_lr_ctr);
    RUN(time_base);
    RUN(machine_state);
    RUN(calls_out);
    RUN(nothing_to_do);
    RUN(all_traps);
    RUN(stops);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
