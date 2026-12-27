// Runs every case of a family twice from the same state, translated and on the processor (or against what one answered: judge.hpp), and compares registers, defined
// flags, vectors, the x87 unit and memory (cases.hpp).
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
    // A register of the x87 unit: numbers around 1, whole ones, both ends of the range, and one of each odd kind (zeros, infinities, NaNs, denormals, and the patterns that
    // the 387 and its followers refuse).
    void x87(uint8_t* bytes) {
        constexpr uint64_t kTop = 1ull << 63, kQuiet = 1ull << 62;
        const uint64_t v = next();
        uint64_t m = next() | kTop;
        uint32_t exponent = 0x3FFF;
        switch (v & 15) {
        case 0: case 1: case 2: case 3: exponent += uint32_t(v >> 8 & 127) - 63; break;
        case 4: case 5: case 6: exponent += uint32_t(v >> 8 & 7) - 3; m = m >> (v >> 16 & 63) << (v >> 16 & 63) | kTop; break;                 // few digits: products and ties are exact
        case 7: case 8: m = number() | 1; for (exponent += 63; !(m & kTop); --exponent) m <<= 1; break;
        case 9: exponent = 0; m = 0; break;
        case 10: exponent = 0x7FFF; m = kTop; break;
        case 11: exponent = 0x7FFF; m = kTop | (v >> 8 & 1 ? kQuiet : 0) | m >> 2 | 1; break;
        case 12: exponent = 0; m = v >> 8 & 1 ? m : (m >> 1 >> (v >> 16 & 63)) | 1; break;
        case 13: exponent = uint32_t(v >> 8 & 0x7FFF); m &= ~kTop; break;
        case 14: exponent = uint32_t(v >> 8 & 63) + 1; break;
        default: exponent = 0x7FFE - uint32_t(v >> 8 & 63); break;
        }
        const uint16_t end = uint16_t(exponent | (v >> 63) << 15);
        std::memset(bytes, 0, 16);
        std::memcpy(bytes, &m, 8);
        std::memcpy(bytes + 8, &end, 2);
    }
};

static size_t opcode_at(const Case& k) { size_t i = 0; while (i + 1 < k.length && (k.code[i] == 0x66 || (k.code[i] & 0xF0) == 0x40)) ++i; return i; }
static bool is_x87(const Case& k) { const uint8_t opcode = k.code[opcode_at(k)]; return (opcode & 0xF8) == 0xD8 || opcode == 0x9B; }
static bool is_mmx(const Case& k) {                    // an operand mm0..7, not xmm or ymm, or emms
    for (const char* p = k.text; (p = std::strstr(p, "mm")) != nullptr; p += 2) if (p != k.text && (p[-1] == ' ' || p[-1] == ',')) return true;
    return std::strncmp(k.text, "emms", 4) == 0;
}
static bool begins(const Case& k, const char* name) { return std::strncmp(k.text, name, std::strlen(name)) == 0; }
static bool is_mxcsr(const Case& k) { return std::strstr(k.text, "mxcsr") != nullptr; }

// The x87 unit before a case. Every family gets one, and has to leave it as it is; the unit's own get every rounding, precision and depth of the stack.
static void random_x87(Random& random, const Case& k, X64Context& c) {
    for (X64St& r : c.st) random.x87(r.b);
    const uint64_t v = random.next();
    const bool x87 = is_x87(k);
    c.fcw = x87 && (v & 1) ? uint16_t(0x007F | (v >> 1 & 15) << 8) : 0x037F;                                             // every exception stays masked
    c.fsw = uint16_t(v >> 8 & 0x477F);
    c.ftop = uint8_t(v >> 24 & 7);
    const unsigned used = unsigned(v >> 28 & 15), depth = used > 8 ? used - 7 : used;                                    // 1 to 8 registers in use, 0 now and then
    c.ftag = (v >> 32 & 15) == 0 ? uint8_t(v >> 40) : 0;
    if (!c.ftag) for (unsigned i = 0; i < depth; ++i) c.ftag |= uint8_t(1 << ((c.ftop + i) & 7));
    if (is_mmx(k)) for (X64St& r : c.st) { V256 lanes; random.vector(lanes); std::memcpy(r.b, &lanes, 8); }
    // Outside of these ranges the manuals leave the result open: 2^x - 1 from -1 to 1, log2(x + 1) from -0.29 to 0.29.
    if (begins(k, "f2xm1") || begins(k, "fyl2xp1")) {
        uint8_t* const end = c.st[c.ftop].b + 8;
        uint16_t e;
        std::memcpy(&e, end, 2);
        if ((e & 0x7FFF) != 0x7FFF && (e & 0x7FFF) > 0x3FFC) { e = uint16_t((e & 0x8000) | (0x3FFC - (e & 31))); std::memcpy(end, &e, 2); }
    }
}
// fbld reads two decimal digits per byte; what others mean is not defined.
static void decimal_digits(uint8_t* bytes, size_t count) { for (size_t i = 0; i < count; ++i) bytes[i] = uint8_t(((bytes[i] >> 4) % 10) << 4 | (bytes[i] & 15) % 10); }

// Two values of the unit under CaseOptions::estimate (the functions like fsin, which differ between processors): no further apart than 2^-48 of their size, or one step of the smallest
// denormals. Otherwise all 80 bits count.
static bool close_enough(const X64St& a, const X64St& b) {
    uint16_t ea, eb;
    std::memcpy(&ea, a.b + 8, 2);
    std::memcpy(&eb, b.b + 8, 2);
    const auto near_to = [](uint64_t x, uint64_t y, uint64_t d) { return (x > y ? x - y : y - x) <= d; };
    if (ea == eb) return near_to(a.mm, b.mm, (ea & 0x7FFF) == 0x7FFF ? 0 : (a.mm >> 48) + 1);
    if (((ea ^ eb) & 0x8000) || !near_to(ea, eb, 1)) return false;                                                        // else one below a power of two, one above
    const X64St &larger = ea > eb ? a : b, &smaller = ea > eb ? b : a;
    return (ea & 0x7FFF) != 0x7FFF && (eb & 0x7FFF) != 0x7FFF && near_to(larger.mm, 1ull << 63, 1 << 15) && near_to(smaller.mm, ~0ull, 1 << 15);
}

// What of the unit differs: null when nothing does.
static const char* x87_difference(const Case& k, const X64Context& ours, const X64Context& theirs, int& where) {
    if (ours.fcw != theirs.fcw) return "x87 control word";
    // cvtpi2ps from memory leaves the unit alone on AMD's processors, the console's too; Intel's manual says that it changes to the state of MMX all the same.
    const bool intel = begins(k, "cvtpi2ps") && !is_mmx(k) && theirs.ftop == 0 && theirs.ftag == 0xFF;
    if (ours.ftop != theirs.ftop && !intel) return "x87 top";
    if (ours.ftag != theirs.ftag && !intel) return "x87 tags";
    // C1 is how a result was rounded, which an estimate cannot know; fcomi and its kin leave it on AMD's processors, the console's too, and clear it on Intel's.
    const uint16_t c1 = k.estimate || std::strstr(k.text, "comi") ? 0x0200 : 0;
    if ((ours.fsw ^ theirs.fsw) & uint16_t(~c1)) return "x87 status word";
    for (where = 0; where < 8; ++where) if (std::memcmp(ours.st[where].b, theirs.st[where].b, 10) != 0 && !(k.estimate && close_enough(ours.st[where], theirs.st[where]))) return "x87 register";
    return nullptr;
}
static void print_x87(const char* who, const X64Context& c) {
    std::printf("    %-9s fcw %04x fsw %04x top %d tags %02x ", who, c.fcw, c.fsw, c.ftop, c.ftag);
    for (int i = 0; i < 8; ++i) { uint16_t e; std::memcpy(&e, c.st[(c.ftop + i) & 7].b + 8, 2); std::printf(" %04x:%016llx", e, (unsigned long long)c.st[(c.ftop + i) & 7].mm); }
    std::printf("\n");
}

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
            if (is_mxcsr(k)) {                         // any value in the register, and in memory only what the processor takes: the upper half 0
                start.mxcsr = uint32_t(random.next() & 0xFFFF);
                for (size_t i = 2; i < kMemory; i += 4) before[i] = before[i + 1] = 0;
            }
            random_x87(random, k, start);
            if (begins(k, "fbld")) decimal_digits(before + 1024, 256);
            // what fnstenv and fnsave say about the last instruction and its operand is this program's own (the translation writes 0): four words after the first three
            const size_t word = k.code[0] == 0x66 ? 2 : 4;
            const Apart apart = begins(k, "fnstenv") || begins(k, "fnsave") ? Apart{1024 + 0x40 + 3 * word, 4 * word} : Apart{};

            X64Context ours = start, theirs;
            std::memcpy(memory, before, kMemory);
            bool trapped = false;
            // The function is `instruction; ret`, and the translated ret only moves rsp.
            try { const nue::legacy::x64::HostFloatMode keep; translated(ours); } catch (const Trap&) { trapped = true; }
            if (!judge.trapped(trapped)) { std::printf("  FAIL %s  (round %d): %s\n", k.text, round, trapped ? "a divide error that is not one" : "no divide error"); return 1; }
            if (trapped) { ++traps; continue; }        // a divide error: the processor would stop this program
            ours.r[X64_RSP] -= 8;                      // what `ret` took away
            std::memcpy(first, memory, kMemory);
            std::memcpy(memory, before, kMemory);
            const uint64_t memory_after = judge.run(start, theirs, memory, apart);
            ++run;

            const char* what = nullptr;
            int where = 0;
            for (int i = 0; i < 16 && !what; ++i) if (ours.r[i] != theirs.r[i]) { what = "register"; where = i; }
            for (int i = 0; i < 16 && !what; ++i)
                if (std::memcmp(&ours.v[i], &theirs.v[i], 32) != 0 && !((k.estimate || k.float_bytes) && close_enough(k, ours.v[i], theirs.v[i]))) { what = "vector"; where = i; }
            const uint64_t mine = x64_flags_word(ours), real = x64_flags_word(theirs), compared = kFlags & ~k.ignored_flags;
            if (!what && ((mine ^ real) & compared)) what = "flags";
            if (!what && is_mxcsr(k) && ours.mxcsr != theirs.mxcsr) what = "MXCSR";         // of the others the sticky flags would differ, which nobody keeps
            if (!what) what = x87_difference(k, ours, theirs, where);
            if (!what && hash_of(first, apart) != memory_after) what = "memory";
            if (!what) continue;
            if (failed) continue;                      // one state per case is enough to see it; a recording has to be read to the end
            failed = true;
            ++wrong;
            std::printf("  FAIL %s  (round %d): %s %d\n", k.text, round, what, where);
            for (int i = 0; i < 16; ++i)
                if (start.r[i] != ours.r[i] || start.r[i] != theirs.r[i] || i < 3) std::printf("    r%-2d %016llx -> %016llx, processor %016llx\n", i, (unsigned long long)start.r[i], (unsigned long long)ours.r[i], (unsigned long long)theirs.r[i]);
            if (std::strcmp(what, "vector") == 0)
                for (int i : {0, 1, 2, where}) for (const V256* v : {&start.v[i], &ours.v[i], &theirs.v[i]}) std::printf("    v%-2d %016llx %016llx %016llx %016llx\n", i, (unsigned long long)v->q[3], (unsigned long long)v->q[2], (unsigned long long)v->q[1], (unsigned long long)v->q[0]);
            if (is_x87(k) || is_mmx(k) || std::strncmp(what, "x87", 3) == 0) { print_x87("before", start); print_x87("after", ours); print_x87("processor", theirs); }
            std::printf("    flags %03llx -> %03llx, processor %03llx (compared %03llx)\n", (unsigned long long)x64_flags_word(start), (unsigned long long)mine, (unsigned long long)real, (unsigned long long)compared);
        }
    }
    std::printf("%zu cases, %d comparisons, %d wrong, %d divide errors, %d cases this processor does not have. Compared with %s\n", std::size(kCases), run, wrong, traps, skipped,
                judge.recorded() ? "what was recorded" : Native::name().c_str());
    if (!judge.complete()) { std::printf("the recording is of another list of cases\n"); return 1; }
    return wrong != 0 || run == 0;
}
