// Runs the functions of wild_make.hpp without the passes and with them, with an interrupt at every loop and every function: after each call the results, the memory of the guest
// and the registers that belong to the caller have to be the same.
#include "passes/both.hpp"

using namespace nue::legacy::ppc::test;

namespace {
Both* g_both;
constexpr uint32_t kPointers = 0x400;
uint32_t g_handler;
int g_interrupts;
uint64_t g_system;                                                      // what the system calls were asked, in order

template <class R, class... A> R call(PPCContextCell& c, uint8_t* base, uint32_t address, A... a) { return call_cell_code<R>(c, base, address, 0x1234, a...); }
template <class R, class... A> R call(PPCContext750& c, uint8_t* base, uint32_t address, A... a) { return call750<R>(c, base, address, a...); }

void interrupt(PPCContext& c, uint8_t* base) {
    static bool inside = false;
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
        m.hooks.enter = [](PPCContext& c, uint8_t* base, uint32_t) { interrupt(c, base); };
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

bool same_after(uint32_t address, const char* name, Noise& noise) {
    Both& b = *g_both;
    const uint64_t a[4] = {noise.next() >> (noise.next() & 63), uint32_t(noise.next()), noise.next() & 0xFF, uint32_t(noise.next())};
    const double f1 = double(int64_t(noise.next()) >> 40) / 1024;
    uint64_t system[2] = {};
    int interrupts[2] = {}, k = 0;
    // Both::run, with what the system and the interrupts saw of each
    b.each([&](Machine& m) {
        g_system = 0;
        g_interrupts = 0;
        PPCFPSCRRegister::setcsr(m.ctx.fpscr.csr);
        ppc_write_fpscr(m.ctx, 0, ~0u);
        mark_kept(m.ctx);
        mark_scratch(m.ctx);
        m.ctx.f1.f64 = f1;
        set_second_half(m.ctx.f1, std::bit_cast<uint64_t>(f1));
        m.run(address, a[0], a[1], a[2], a[3]);
        system[k] = g_system;
        interrupts[k++] = g_interrupts;
    });
    const bool result = b.plain.ctx.r3.u32 == b.fast.ctx.r3.u32, memory = b.same_memory(kData, kDataBytes), calls = system[0] == system[1] && interrupts[0] == interrupts[1];
    PPCContext untouched = b.plain.ctx;
    mark_kept(untouched);
    const std::string marks = kept(untouched);
    const bool back = kept(b.plain.ctx) == marks && kept(b.fast.ctx) == marks;
    if (result && memory && calls && back) return true;
    std::printf("  %s(%llx, %llx, %llx, %llx): %08x, and with the passes %08x\n", name, (unsigned long long)a[0], (unsigned long long)a[1], (unsigned long long)a[2], (unsigned long long)a[3],
                b.plain.ctx.r3.u32, b.fast.ctx.r3.u32);
    if (!calls) std::printf("       system calls %016llx and %016llx, interrupts %d and %d\n", (unsigned long long)system[0], (unsigned long long)system[1], interrupts[0], interrupts[1]);
    if (!back) { std::printf("       registers of the caller\n"); show_difference(marks, kept(b.plain.ctx)); show_difference(marks, kept(b.fast.ctx)); }
    int shown = 0;
    for (uint32_t at = 0; at < kDataBytes && shown < 8; at += 4)
        if (!b.same_memory(kData + at, 4)) { ++shown; std::printf("       data + %03x: %08x and %08x\n", at, from_be<uint32_t>(b.plain.base + kData + at), from_be<uint32_t>(b.fast.base + kData + at)); }
    std::memcpy(b.fast.base + kData, b.plain.base + kData, kDataBytes);         // the next one begins alike
    return false;
}

TEST_CASE(functions_at_random) {
    Both& b = *g_both;
    Noise noise;
    std::vector<std::pair<uint32_t, std::string>> all;
    for (const FunctionSeed& f : b.plain.program.functions) {
        bool pointed_at = f.name.rfind("f0_", 0) == 0;
        for (uint32_t at = kPointers; at < 0x800 && !pointed_at; at += 4) pointed_at = from_be<uint32_t>(b.plain.base + kData + at) == f.address;
        if (pointed_at) all.push_back({f.address, f.name});
    }
    CHECK(all.size() > 40);
    int wrong = 0;
    uint64_t results = 0;
    for (int round = 0; round < 20; ++round)
        for (const auto& [address, name] : all) {
            const bool good = same_after(address, name.c_str(), noise);
            CHECK(good);
            results = results * 31 + b.plain.ctx.r3.u32;
            if (!good && ++wrong > 40) return;
        }
    std::printf("  %zu functions, results %016llx\n", all.size(), (unsigned long long)results);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Both both;
    g_both = &both;
    CHECK(both.open(argv));
    if (nue_test::failures()) return 1;
    set_up();
    RUN(functions_at_random);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
