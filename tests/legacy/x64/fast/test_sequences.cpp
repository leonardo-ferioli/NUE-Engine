// The random functions of make_sequences.cpp, each run by the ordinary translation and by the one of --fast from the same states: registers, vectors, the x87 unit,
// memory, the stack and the traps have to be the same, also in what a function of the host sees that is called in the middle.
//
//   nue_test_legacy_x64_fast_sequences <folder of the guest and of the generated code>
//   NUE_X64_ROUNDS=<n>   states per function (default 200)
#include "nue_test.h"
#include "support/host.hpp"
#include "guest_block.hpp"

#include "fast_sysv.h"
#include "fast_win64.h"
#include "plain_sysv.h"
#include "plain_win64.h"

#include <fstream>
#include <vector>

namespace x64 = nue::legacy::x64;
using namespace nue::x64test;

struct Sequence { uint32_t rva, flags; const char* what; };
#include "sysv_functions.h"
#include "win64_functions.h"

namespace {

constexpr size_t kStackBytes = 1 << 16, kWatched = 8192;       // of the stack: more than these functions use
alignas(64) uint8_t g_block[kBlockBytes], g_stack[kStackBytes];
bool g_system_v = true;

struct State { X64Context c; uint8_t block[kBlockBytes], stack[kWatched]; bool trapped; uint64_t address; std::string why; };
struct Side { const X64Module& module; const char* name; };

// A function of the host. What it returns depends on everything it can see, and it leaves nothing alone that the convention lets it change.
void twist(X64Context& c) {
    uint64_t all = 0;
    const auto mix = [&](uint64_t v) { all = (all ^ v) * 0x9E3779B97F4A7C15ull; all ^= all >> 29; };
    for (const uint64_t r : c.r) mix(r);
    for (const V256& v : c.v) for (const uint64_t q : v.q) mix(q);
    for (const unsigned n : {0u, 1u, 2u, 6u, 7u, 8u, 9u, 10u, 11u}) if (g_system_v || (n != 6 && n != 7)) { mix(n); c.r[n] = all; }
    for (unsigned n = 0; n < 16; ++n) for (unsigned i = g_system_v || n < 6 ? 0 : 2; i < 4; ++i) { mix(n); c.v[n].q[i] = all; }
    c.cf = all & 1; c.zf = all >> 1 & 1; c.sf = all >> 2 & 1; c.of = all >> 3 & 1; c.pf = all >> 4 & 1; c.af = all >> 5 & 1;
    c.r[X64_RSP] += 8;
}

uint64_t number(Random& random) {
    static constexpr uint64_t kEdges[] = {0, 1, ~0ull, 0x7F, 0x80, 0x7FFFFFFF, 0x80000000, 0x8000000000000000};
    const uint64_t v = random.next();
    return v >> 62 == 0 ? kEdges[v & 7] : v >> 62 == 1 ? v & 0xFF : v;
}

void prepare(Random& random, State& s, uint64_t host) {
    x64::reset_context(g_system_v ? x64::Abi::SysV : x64::Abi::Win64, s.c, reinterpret_cast<uint64_t>(g_stack) + kStackBytes - 64);
    for (unsigned n = 0; n < 16; ++n) if (n != kSp) s.c.r[n] = number(random);
    s.c.r[kBx] = reinterpret_cast<uint64_t>(g_block) + kBlockMiddle;
    for (V256& v : s.c.v) for (uint64_t& q : v.q) q = number(random);
    const uint64_t f = random.next();
    s.c.cf = f & 1; s.c.zf = f >> 1 & 1; s.c.sf = f >> 2 & 1; s.c.of = f >> 3 & 1; s.c.pf = f >> 4 & 1; s.c.af = f >> 5 & 1;
    for (size_t i = 0; i < kBlockBytes; i += 8) { const uint64_t v = number(random); std::memcpy(s.block + i, &v, 8); }
    for (uint32_t n = 0; n < 4; ++n) { const uint32_t mode = s.c.mxcsr | n << 13; std::memcpy(s.block + kBlockMiddle + kModes + 4 * n, &mode, 4); }
    std::memcpy(s.block + kBlockMiddle + kHost, &host, 8);
}

void run(uint64_t target, const State& before, State& after) {
    after.c = before.c;
    after.trapped = false;
    after.address = 0;
    after.why.clear();
    std::memcpy(g_block, before.block, sizeof g_block);
    std::memset(g_stack + kStackBytes - kWatched, 0, kWatched);
    g_ticks = 1000;
    {
        const x64::HostFloatMode keep;
        x64::apply_mxcsr(after.c.mxcsr);
        try { x64::enter(g_system_v ? x64::Abi::SysV : x64::Abi::Win64, after.c, target, nullptr, 0); }
        catch (const Trap& t) { after.trapped = true; after.address = t.address; after.why = t.why; }
    }
    std::memcpy(after.block, g_block, sizeof g_block);
    std::memcpy(after.stack, g_stack + kStackBytes - kWatched, kWatched);
}

// What differs; null: nothing.
const char* difference(const State& a, const State& b, uint32_t flags, int& where) {
    where = 0;
    if (a.trapped != b.trapped || a.address != b.address || a.why != b.why) return "trap";
    for (where = 0; where < 16; ++where) if (a.c.r[where] != b.c.r[where]) return "register";
    for (where = 0; where < 16; ++where) if (std::memcmp(&a.c.v[where], &b.c.v[where], 32) != 0) return "vector";
    for (where = 0; where < 8; ++where) if (std::memcmp(a.c.st[where].b, b.c.st[where].b, 10) != 0) return "x87 register";
    where = 0;
    if (a.c.df != b.c.df) return "direction flag";
    if (!a.trapped && ((x64_flags_word(a.c) ^ x64_flags_word(b.c)) & flags)) return "flags";
    if (a.c.mxcsr != b.c.mxcsr || a.c.fcw != b.c.fcw || a.c.fsw != b.c.fsw || a.c.ftop != b.c.ftop || a.c.ftag != b.c.ftag) return "control word";
    for (where = 0; where < kBlockBytes; ++where) if (a.block[where] != b.block[where]) return "byte of the block";
    for (where = 0; where < int(kWatched); ++where) if (a.stack[where] != b.stack[where]) return "byte of the stack";
    return nullptr;
}

// The generated function, for whoever reads the log of a machine that is not his.
void print_code(const std::string& folder, const char* module, uint32_t rva) {
    char name[64];
    std::snprintf(name, sizeof name, "%s_%08x) {", module, rva);
    std::ifstream file(folder + "/" + module + "_0000.cpp");
    bool inside = false;
    for (std::string line; std::getline(file, line);) {
        inside = inside || (line.starts_with("X64_FUNC(") && line.find(name) != std::string::npos);
        if (inside) std::printf("  | %s\n", line.c_str());
        if (inside && line == "}") return;
    }
}

template <size_t N>
void compare(const std::string& folder, const char* abi, const Sequence (&functions)[N], const Side& plain, const Side& fast, unsigned instructions, unsigned different) {
    std::vector<uint8_t> image(1 << 20);
    std::FILE* const file = std::fopen((folder + "/" + abi + ".bin").c_str(), "rb");
    const size_t bytes = file ? std::fread(image.data(), 1, image.size(), file) : 0;
    if (file) std::fclose(file);
    CHECK(bytes > 0);
    CHECK(different >= 180);
    const uint64_t base = reinterpret_cast<uint64_t>(image.data());
    *plain.module.image = *fast.module.image = base;
    g_system_v = std::strcmp(abi, "sysv") == 0;
    static const uint64_t host = x64::add_host(&twist, "twist");
    const char* const text = std::getenv("NUE_X64_ROUNDS");
    const int rounds = text ? std::atoi(text) : 200;
    std::vector<State> starts(size_t(rounds), State{}), expected(size_t(rounds), State{});
    State ours{};
    Random random{0xA4093822299F31D0ull};
    int runs = 0, traps = 0, wrong = 0;
    for (const Sequence& f : functions) {
        CHECK(x64::add_image(plain.name, base, bytes, plain.module.functions, *plain.module.function_count));
        for (int i = 0; i < rounds; ++i) { prepare(random, starts[size_t(i)], host); run(base + f.rva, starts[size_t(i)], expected[size_t(i)]); }
        x64::remove_image(base);
        CHECK(x64::add_image(fast.name, base, bytes, fast.module.functions, *fast.module.function_count));
        for (int i = 0; i < rounds; ++i) {
            const State& theirs = expected[size_t(i)];
            run(base + f.rva, starts[size_t(i)], ours);
            ++runs;
            traps += theirs.trapped;
            int where = 0;
            const char* const what = difference(ours, theirs, f.flags, where);
            if (!what) continue;
            ++wrong;
            std::printf("  FAIL %s+%x (%s), state %d: %s %d\n", abi, f.rva, f.what, i, what, where);
            if (std::strcmp(what, "register") == 0) std::printf("    %016llx, ordinary %016llx\n", (unsigned long long)ours.c.r[where], (unsigned long long)theirs.c.r[where]);
            if (std::strcmp(what, "vector") == 0)
                for (const V256* v : {&ours.c.v[where], &theirs.c.v[where]}) std::printf("    %016llx %016llx %016llx %016llx\n", (unsigned long long)v->q[3], (unsigned long long)v->q[2], (unsigned long long)v->q[1], (unsigned long long)v->q[0]);
            if (std::strcmp(what, "flags") == 0) std::printf("    %03llx, ordinary %03llx, compared %03x\n", (unsigned long long)x64_flags_word(ours.c), (unsigned long long)x64_flags_word(theirs.c), f.flags);
            if (std::strcmp(what, "trap") == 0) std::printf("    %d %llx %s, ordinary %d %llx %s\n", ours.trapped, (unsigned long long)ours.address, ours.why.c_str(), theirs.trapped, (unsigned long long)theirs.address, theirs.why.c_str());
            if (wrong <= 2) print_code(folder, fast.name, f.rva);
            break;                                     // one state of a function is enough
        }
        x64::remove_image(base);
    }
    CHECK_EQ(wrong, 0);
    CHECK(traps > 0 && traps < runs);                   // some of both
    std::printf("%s: %zu functions, %u instructions, %u different ones, %d runs, %d ended by a trap, %d functions wrong. Compared with the ordinary translation\n", abi, N, instructions, different, runs, traps, wrong);
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    const std::string folder = argv[1];
    compare(folder, "sysv", k_sysv, {plain_sysv_module, "plain_sysv"}, {fast_sysv_module, "fast_sysv"}, k_sysv_instructions, k_sysv_different);
    compare(folder, "win64", k_win64, {plain_win64_module, "plain_win64"}, {fast_win64_module, "fast_win64"}, k_win64_instructions, k_win64_different);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
