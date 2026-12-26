// Runs every case of a family twice from the same state, translated and on the processor (or against what one answered: judge.hpp), and compares registers, defined
// flags, vectors and memory (cases.hpp).
//   NUE_X64_CASE=<part of the text> runs those only;   NUE_X64_ROUNDS=<n> states per case (default 400; 100 with a recording, the same number on both sides)
#include "nue_test.h"
#include "support/host.hpp"
#include "judge.hpp"
#include "cases.h"

#include "nue/vm.h"

#include <cmath>
#include <iterator>
#include <vector>

using namespace nue::x64test;

struct Case { uint64_t rva; const char* text; uint8_t code[16]; size_t length; uint32_t ignored_flags; const char* set; bool estimate, string; unsigned float_bytes; };
static const Case kCases[] = {
#include "cases.inc"
};
static constexpr uint32_t kFlags = X64_F_CF | X64_F_PF | X64_F_AF | X64_F_ZF | X64_F_SF | X64_F_DF | X64_F_OF;

struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state * 0x2545F4914F6CDD1Dull; }
    uint64_t number() {                                // many of the values where things change
        static constexpr uint64_t kEdges[] = {0, 1, 2, ~0ull, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0xFFFFFFFF80000000};
        const uint64_t v = next();
        switch (v >> 61) { case 0: case 1: return kEdges[v & 15]; case 2: return v & 0xFF; case 3: return uint64_t(int64_t(int8_t(v))); default: return next(); }
    }
    float real() {
        static constexpr float kEdges[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1.5f, 2.5f, -2.5f, 1e10f, -1e10f, 3e38f, 2147483648.0f, -2147483648.0f, 1e-30f, 255.5f, 65535.5f};
        const uint64_t v = next();
        return v >> 62 == 0 ? kEdges[v & 15] : std::ldexp(float(int32_t(v)) / 2147483648.0f, int(v >> 40 & 63) - 31);
    }
    void vector(V256& v) {                             // a quarter each: any bits, integers at the edges, floats, doubles
        switch (next() >> 62) {
        case 0: for (uint64_t& q : v.q) q = next(); break;
        case 1: for (uint64_t& q : v.q) q = number(); break;
        case 2: for (float& f : v.f) f = real(); break;
        default: for (double& d : v.d) d = real(); break;
        }
    }
};

static bool processor_has(const char* set) {
#if defined(__x86_64__)
    if (std::strstr(set, "SSE4A")) { X64Context c{}; Native n; static const uint8_t kCpuid[] = {0x0F, 0xA2}; alignas(16) uint8_t stack[256]; n.load(kCpuid, 2); c.mxcsr = 0x1F80;
        c.r[X64_RSP] = reinterpret_cast<uint64_t>(stack + 128); c.r[X64_RAX] = 0x80000001; n.run(c); return c.r[X64_RCX] >> 6 & 1; }
#endif
    (void)set;
    return true;
}

// Element by element: the same bits, or what the case allows: a NaN for a NaN (CaseOptions::float_bytes), a relative error under 2^-11 (estimate).
static bool close_enough(const Case& k, const V256& a, const V256& b) {
    if (k.float_bytes == 8) {
        for (int i = 0; i < 4; ++i) if (a.q[i] != b.q[i] && !(std::isnan(a.d[i]) && std::isnan(b.d[i])) && !(k.estimate && std::fabs(a.d[i] - b.d[i]) <= std::fabs(b.d[i]) / 2048)) return false;
        return true;
    }
    for (int i = 0; i < 8; ++i)
        if (a.u[i] != b.u[i] && !(k.float_bytes && std::isnan(a.f[i]) && std::isnan(b.f[i])) && !(k.estimate && std::fabs(a.f[i] - b.f[i]) <= std::fabs(b.f[i]) / 2048)) return false;
    return true;
}

// The memory of the cases. Pointers into it are part of the states, so a recording needs it at the same address everywhere.
static uint8_t* case_memory(bool fixed) {
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = 64 << 10;
    if (fixed) { desc.preferred = reinterpret_cast<const void*>(uintptr_t(0x5000000000)); desc.flags = NUE_VM_RESERVE_EXACT; }
    nue_vm_region region = 0;
    void* base = nullptr;
    if (nue_vm_reserve(&desc, &region, &base) != NUE_OK || nue_vm_commit(region, 0, 64 << 10, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) return nullptr;
    return static_cast<uint8_t*>(base);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Judge judge;
    std::string why;
    if (!judge.open(NUE_X64_FAMILY, why)) { std::printf("%s\n", why.c_str()); return std::getenv("NUE_X64_RECORDED") ? 1 : 77; }
    const char* only = judge.keeps() ? nullptr : std::getenv("NUE_X64_CASE");
    const char* rounds_text = std::getenv("NUE_X64_ROUNDS");
    const int rounds = rounds_text ? std::atoi(rounds_text) : judge.keeps() ? 100 : 400;
    std::vector<uint8_t> image(16);
    cases_image = reinterpret_cast<uint64_t>(image.data());      // no case reads its own image

    uint8_t* const memory = case_memory(judge.keeps());
    if (!memory) { std::printf("no memory at the address the states need\n"); return 1; }
    static uint8_t before[kMemory], first[kMemory];
    Random random;
    int run = 0, wrong = 0, traps = 0, skipped = 0;
    for (const Case& k : kCases) {
        if (only && !std::strstr(k.text, only)) continue;
        if (!judge.begin_case(judge.recorded() || processor_has(k.set))) { ++skipped; continue; }
        X64Function* translated = nullptr;
        for (uint32_t i = 0; i < cases_function_count; ++i) if (cases_functions[i].rva == k.rva) translated = cases_functions[i].function;
        if (!translated) { std::printf("  FAIL %s: not translated\n", k.text); return 1; }
        judge.load(k.code, k.length);
        bool failed = false;
        for (int round = 0; round < rounds; ++round) {
            X64Context start{};
            for (uint64_t& r : start.r) r = random.number();
            for (V256& v : start.v) random.vector(v);
            for (size_t i = 0; i + 8 <= kMemory; i += 8) { const uint64_t q = random.next(); std::memcpy(before + i, &q, 8); }
            for (size_t i = 1024; i < 1024 + 256; i += 32) { V256 v; random.vector(v); std::memcpy(before + i, &v, 32); }
            if (round & 1) start.r[X64_RDX] = start.r[X64_RAX] >> 63 && (round & 2) ? ~0ull : 0;      // half of the divisions fit
            start.r[X64_RBX] = reinterpret_cast<uint64_t>(memory + 1024);
            start.r[X64_RSI] = reinterpret_cast<uint64_t>(memory + 1024 + (random.next() & 63));
            start.r[X64_RDI] = reinterpret_cast<uint64_t>(memory + 2048 + (random.next() & 63));
            start.r[X64_RSP] = reinterpret_cast<uint64_t>(memory + 6144);
            start.r[X64_R12] = random.next() & 7;
            const uint64_t f = random.next();
            start.cf = f & 1; start.zf = f >> 1 & 1; start.sf = f >> 2 & 1; start.of = f >> 3 & 1; start.pf = f >> 4 & 1; start.af = f >> 5 & 1;
            if (k.string) {                            // a few elements, both directions, and a quarter of the time a destination that overlaps the source
                start.r[X64_RCX] &= 31;
                start.df = f >> 6 & 1;
                if ((f >> 7 & 3) == 0) start.r[X64_RDI] = start.r[X64_RSI] + (f >> 9 & 7);
            }
            start.mxcsr = 0x1F80;
            start.fcw = 0x037F;

            X64Context ours = start, theirs;
            std::memcpy(memory, before, kMemory);
            bool trapped = false;
            // The function is `instruction; ret`, and the translated ret only moves rsp.
            try { translated(ours); } catch (const Trap&) { trapped = true; }
            if (!judge.trapped(trapped)) { std::printf("  FAIL %s  (round %d): %s\n", k.text, round, trapped ? "a divide error that is not one" : "no divide error"); return 1; }
            if (trapped) { ++traps; continue; }        // a divide error: the processor would stop this program
            ours.r[X64_RSP] -= 8;                      // what `ret` took away
            std::memcpy(first, memory, kMemory);
            std::memcpy(memory, before, kMemory);
            const uint64_t memory_after = judge.run(start, theirs, memory);
            ++run;

            const char* what = nullptr;
            int where = 0;
            for (int i = 0; i < 16 && !what; ++i) if (ours.r[i] != theirs.r[i]) { what = "register"; where = i; }
            for (int i = 0; i < 16 && !what; ++i)
                if (std::memcmp(&ours.v[i], &theirs.v[i], 32) != 0 && !((k.estimate || k.float_bytes) && close_enough(k, ours.v[i], theirs.v[i]))) { what = "vector"; where = i; }
            const uint64_t mine = x64_flags_word(ours), real = x64_flags_word(theirs), compared = kFlags & ~k.ignored_flags;
            if (!what && ((mine ^ real) & compared)) what = "flags";
            if (!what && hash_of(first) != memory_after) what = "memory";
            if (!what) continue;
            if (failed) continue;                      // one state per case is enough to see it; a recording has to be read to the end
            failed = true;
            ++wrong;
            std::printf("  FAIL %s  (round %d): %s %d\n", k.text, round, what, where);
            for (int i = 0; i < 16; ++i)
                if (start.r[i] != ours.r[i] || start.r[i] != theirs.r[i] || i < 3) std::printf("    r%-2d %016llx -> %016llx, processor %016llx\n", i, (unsigned long long)start.r[i], (unsigned long long)ours.r[i], (unsigned long long)theirs.r[i]);
            if (std::strcmp(what, "vector") == 0)
                for (int i : {0, 1, 2, where}) for (const V256* v : {&start.v[i], &ours.v[i], &theirs.v[i]}) std::printf("    v%-2d %016llx %016llx %016llx %016llx\n", i, (unsigned long long)v->q[3], (unsigned long long)v->q[2], (unsigned long long)v->q[1], (unsigned long long)v->q[0]);
            std::printf("    flags %03llx -> %03llx, processor %03llx (compared %03llx)\n", (unsigned long long)x64_flags_word(start), (unsigned long long)mine, (unsigned long long)real, (unsigned long long)compared);
        }
    }
    std::printf("%zu cases, %d comparisons, %d wrong, %d divide errors, %d cases this processor does not have\n", std::size(kCases), run, wrong, traps, skipped);
    if (!judge.complete()) { std::printf("the recording is of another list of cases\n"); return 1; }
    return wrong != 0 || run == 0;
}
