// Runs the functions of wild_make.hpp without the passes and with them, with an interrupt at every loop and every function: after each call the results, the memory of the guest
// and the registers that belong to the caller have to be the same.
//
// With NUE_PASSES_LOST the second program is one whose copies between locals and context can be left out (lose_copies.cpp). Then this asks whether the comparison
// would notice: each of them is left out in turn.
#include "passes/both.hpp"

#include <map>

using namespace nue::legacy::ppc::test;

namespace {
Both* g_both;
constexpr uint32_t kPointers = 0x400, kFunctions = 0x80003200;
constexpr int kPatience = 100000;
uint32_t g_handler;
int g_interrupts, g_entered;
uint64_t g_system;                                                      // what the system calls were asked, in order

template <class R, class... A> R call(PPCContextCell& c, uint8_t* base, uint32_t address, A... a) { return call_cell_code<R>(c, base, address, 0x1234, a...); }
template <class R, class... A> R call(PPCContext750& c, uint8_t* base, uint32_t address, A... a) { return call750<R>(c, base, address, a...); }

void interrupt(PPCContext& c, uint8_t* base) {
    static bool inside = false;
    if (g_interrupts > kPatience) { inside = false; throw Stopped{PPCStop::BadReturn, 0, "it does not end"}; }
    if (inside) return;
    inside = true;
    const PPCContext before = c;
    call<void>(c, base, g_handler);
    c = before;
    c.downcount = 1;
    c.attention = 1;
    inside = false;
    ++g_interrupts;
}

void set_up() {
    g_handler = g_both->plain.at("handler");
    g_both->each([](Machine& m) {
        m.hooks.poll = [](PPCContext& c, uint8_t* base) { c.downcount = 1; interrupt(c, base); };
        // The helpers that save and restore registers are no functions any more where the passes have been.
        m.hooks.enter = [](PPCContext& c, uint8_t* base, uint32_t function) { g_entered += function >= kFunctions && function != g_handler; interrupt(c, base); };
        m.hooks.syscall = [](PPCContext& c, uint8_t*) {                 // reads r3, r4 and r11, changes r3, r4, r12, f2 and CR0
            const uint32_t a = c.r3.u32, b = c.r4.u32, n = c.r11.u32;
            g_system = (g_system ^ (uint64_t(a) << 32 | b) ^ n) * 0x100000001B3ull;
            c.r3.u64 = a * 31 + n;
            c.r4.u64 = b ^ a;
            c.r12.u64 = n;
            c.f2.f64 = double(int32_t(n)) - 50;
            set_second_half(c.f2, std::bit_cast<uint64_t>(double(n)));
            c.cr0.set(a & 15);
        };
        m.ctx.downcount = 1;
        m.ctx.attention = 1;
    });
}

struct Asked { uint64_t r[4]; double f1; };
struct Seen { uint64_t system = 0; int entered = 0; bool stopped = false; };
Seen run(Machine& m, uint32_t address, const Asked& a) {
    g_system = 0;
    g_interrupts = g_entered = 0;
    PPCFPSCRRegister::setcsr(m.ctx.fpscr.csr);
    ppc_write_fpscr(m.ctx, 0, ~0u);
    mark_kept(m.ctx);
    mark_scratch(m.ctx);
    m.ctx.f1.f64 = a.f1;
    set_second_half(m.ctx.f1, std::bit_cast<uint64_t>(a.f1));
    m.ctx.xer.so = a.r[2] & 1;
    Seen s;
    try { m.run(address, a.r[0], a.r[1], a.r[2], a.r[3]); } catch (const Stopped&) { s.stopped = true; }
    s.system = g_system;
    s.entered = g_entered;
    return s;
}

// Runs a function on both machines. `aloud`: what is different is printed.
bool same_after(uint32_t address, const char* name, Noise& noise, bool aloud) {
    Both& b = *g_both;
    Asked a;
    a.r[0] = noise.next() >> 20;
    a.r[1] = uint32_t(noise.next());
    a.r[2] = noise.next() & 0xFF;
    a.r[3] = uint32_t(noise.next());
    a.f1 = double(int64_t(noise.next()) >> 40) / 1024;
    const Seen one = run(b.plain, address, a), two = run(b.fast, address, a);
    const bool result = b.plain.ctx.r3.u32 == b.fast.ctx.r3.u32, memory = b.same_memory(kData, kDataBytes);
    const bool calls = one.system == two.system && one.entered == two.entered && !one.stopped && !two.stopped;
    PPCContext untouched = b.plain.ctx;
    mark_kept(untouched);
    const std::string marks = kept(untouched);
    const bool back = kept(b.plain.ctx) == marks && kept(b.fast.ctx) == marks;
    if (result && memory && calls && back) return true;
    if (!aloud) return false;
    std::printf("  %s(%llx, %llx, %llx, %llx): %08x, and with the passes %08x\n", name, (unsigned long long)a.r[0], (unsigned long long)a.r[1], (unsigned long long)a.r[2], (unsigned long long)a.r[3],
                b.plain.ctx.r3.u32, b.fast.ctx.r3.u32);
    if (!calls) std::printf("       system calls %016llx and %016llx, functions entered %d and %d, stopped %d and %d\n", (unsigned long long)one.system, (unsigned long long)two.system, one.entered, two.entered,
                            one.stopped, two.stopped);
    if (!back) { std::printf("       registers of the caller\n"); show_difference(marks, kept(b.plain.ctx)); show_difference(marks, kept(b.fast.ctx)); }
    int shown = 0;
    for (uint32_t at = 0; at < kDataBytes && shown < 8; at += 4)
        if (!b.same_memory(kData + at, 4)) { ++shown; std::printf("       data + %03x: %08x and %08x\n", at, from_be<uint32_t>(b.plain.base + kData + at), from_be<uint32_t>(b.fast.base + kData + at)); }
    std::memcpy(b.fast.base + kData, b.plain.base + kData, kDataBytes);         // the next one begins alike
    return false;
}

// The functions that keep to the calling convention, so that the host may call them: the first level, and those that a pointer names.
std::vector<std::pair<uint32_t, std::string>> callable() {
    std::vector<std::pair<uint32_t, std::string>> all;
    for (const FunctionSeed& f : g_both->plain.program.functions) {
        bool pointed_at = f.name.rfind("f0_", 0) == 0;
        for (uint32_t at = kPointers; at < 0x800 && !pointed_at; at += 4) pointed_at = from_be<uint32_t>(g_both->plain.base + kData + at) == f.address;
        if (pointed_at) all.push_back({f.address, f.name});
    }
    return all;
}

[[maybe_unused]] TEST_CASE(functions_at_random) {
    Noise noise;
    const auto all = callable();
    CHECK(all.size() > 24);
    int wrong = 0;
    uint64_t results = 0;
    for (int round = 0; round < 20; ++round)
        for (const auto& [address, name] : all) {
            const bool good = same_after(address, name.c_str(), noise, true);
            CHECK(good);
            results = results * 31 + g_both->plain.ctx.r3.u32;
            if (!good && ++wrong > 40) return;
        }
    std::printf("  %zu functions, results %016llx\n", all.size(), (unsigned long long)results);
}
}  // namespace

#if defined(NUE_PASSES_LOST)
int g_lost = -1;                                                        // the copy that is left out
unsigned char g_made[kCopies];
namespace {
// Not every one is missed. A register that the callee reads on one of its ways is given to it on all; a copy for whoever might be there, by the calling convention or in a hook, is made for nobody
// here; and half of the functions are called by none of the others. But of those at a call by name, which are there because the other side reads the register, many have to be.
TEST_CASE(a_copy_less) {
    Both& b = *g_both;
    const auto all = callable();
    const std::vector<uint8_t> data(b.plain.base + kData, b.plain.base + kData + kDataBytes);
    const auto differs = [&](int copy) {
        g_lost = copy;
        Noise noise;
        b.each([&](Machine& m) { std::memcpy(m.base + kData, data.data(), data.size()); m.ctx.downcount = 1; m.ctx.attention = 1; });
        for (int round = 0; round < 6; ++round) for (const auto& [address, name] : all) if (!same_after(address, name.c_str(), noise, false)) return true;
        return false;
    };
    CHECK(!differs(-1));
    const std::vector<unsigned char> made(g_made, g_made + kCopies);
    std::map<std::string, std::pair<int, int>> kinds;                   // of place -> missed, all
    std::string not_missed;
    for (int k = 0; k < kCopies; ++k) {
        auto& [seen, count] = kinds[made[k] ? kCopyPlaces[k] : "where nobody comes"];
        const bool missed = made[k] && differs(k);
        ++count;
        seen += missed;
        if (made[k] && !missed && std::strstr(kCopyPlaces[k], "by name") && not_missed.size() < 2000) not_missed += std::string(kCopyNames[k]) + ";  ";
    }
    g_lost = -1;
    CHECK(!differs(-1));
    for (const auto& [place, n] : kinds) std::printf("  %-28s %4d of %4d are missed\n", place.c_str(), n.first, n.second);
    std::printf("  by name, and not missed: %s\n", not_missed.c_str());
    const auto part = [&](const char* place, int percent) { const auto& [seen, count] = kinds[place]; return seen > 15 && seen * 100 > count * percent; };
    CHECK(part("before a call by name", 50));
    CHECK(part("after a call by name", 25));
    CHECK(part("at the start", 20));
}
}  // namespace
#endif

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Both both;
    g_both = &both;
    CHECK(both.open(argv));
    if (nue_test::failures()) return 1;
    set_up();
#if defined(NUE_PASSES_LOST)
    RUN(a_copy_less);
#else
    RUN(functions_at_random);
#endif
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
