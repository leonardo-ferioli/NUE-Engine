// The random functions of make_sequences.cpp, each run by the ordinary translation and by the one of --fast from the same states: registers, vectors, the x87
// unit, memory, the stack and the traps have to be the same, also in what a function of the host sees that is called in the middle.
//
//   nue_test_legacy_x64_fast_sequences <folder of the guest and of the generated code>
//   NUE_X64_ROUNDS=<n>   states per function (default 1000)
//
// The system puts the block, the stack and the image somewhere else every time, and addresses get into registers and flags: no two runs are the same. So every
// state also has places of its own for the block and the stack, and a crash says which function it was in and what the registers were.
#include "nue_test.h"
#include "support/host.hpp"
#include "guest_block.hpp"

#include "fast_sysv.h"
#include "fast_win64.h"
#include "plain_sysv.h"
#include "plain_win64.h"

#include <csignal>
#include <fstream>
#include <iterator>
#include <vector>

namespace x64 = nue::legacy::x64;
using namespace nue::x64test;

struct Sequence { uint32_t rva, flags; const char* what; };
#include "sysv_functions.h"
#include "win64_functions.h"

namespace {

constexpr size_t kStackBytes = 1 << 16, kWatched = 8192;       // of the stack: more than these functions use
constexpr size_t kPlaces = 64;
alignas(64) uint8_t g_memory[kBlockBytes + kPlaces * 64], g_stack[kStackBytes];
bool g_system_v = true;

struct State { X64Context c; uint8_t block[kBlockBytes], stack[kWatched]; size_t block_at; bool trapped; uint64_t address; std::string why; };
struct Side { const X64Module& module; const char* name; };

struct { const char* module = "nothing"; uint32_t rva = 0; int state = 0; uint64_t image = 0; const X64Context* c = nullptr; } g_running;

// An address that is none: the guest or the translation went wrong. What is in the context is all of it for the ordinary translation, and what it got last for
// --fast.
void crashed(int) {
    const auto number_of = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    std::printf("  FAIL %s+%x, state %d: a crash. image %llx block %llx stack %llx\n", g_running.module, g_running.rva, g_running.state,
                number_of(g_running.image), number_of(reinterpret_cast<uint64_t>(g_memory)), number_of(reinterpret_cast<uint64_t>(g_stack)));
    for (unsigned n = 0; n < 16 && g_running.c; ++n) std::printf("    r%-2u %016llx%s", n, number_of(g_running.c->r[n]), n % 4 == 3 ? "\n" : "");
    std::_Exit(1);
}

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
    const uint64_t top = reinterpret_cast<uint64_t>(g_stack) + kStackBytes - 64 - random.below(kPlaces) * 16;
    x64::reset_context(g_system_v ? x64::Abi::SysV : x64::Abi::Win64, s.c, top);
    s.block_at = random.below(kPlaces) * 64;
    for (unsigned n = 0; n < 16; ++n) if (n != kSp) s.c.r[n] = number(random);
    s.c.r[kBx] = reinterpret_cast<uint64_t>(g_memory) + s.block_at + kBlockMiddle;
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
    std::memcpy(g_memory + before.block_at, before.block, kBlockBytes);
    g_running.c = &after.c;
    std::memset(g_stack + kStackBytes - kWatched, 0, kWatched);
    g_ticks = 1000;
    {
        const x64::HostFloatMode keep;
        x64::apply_mxcsr(after.c.mxcsr);
        try { x64::enter(g_system_v ? x64::Abi::SysV : x64::Abi::Win64, after.c, target, nullptr, 0); }
        catch (const Trap& t) { after.trapped = true; after.address = t.address; after.why = t.why; }
    }
    std::memcpy(after.block, g_memory + before.block_at, kBlockBytes);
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

void print_difference(const State& ours, const State& theirs, const char* what, int where) {
    const auto number_of = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    const auto is = [&](const char* name) { return std::strcmp(what, name) == 0; };
    for (const State* s : {&ours, &theirs}) {
        std::printf("    %-9s", s == &ours ? "--fast" : "ordinary");
        if (is("register")) std::printf("%016llx", number_of(s->c.r[where]));
        if (is("vector")) for (int i = 4; i-- != 0;) std::printf("%016llx ", number_of(s->c.v[where].q[i]));
        if (is("flags")) std::printf("%03llx", number_of(x64_flags_word(s->c)));
        if (s->trapped) std::printf(" trap at %llx: %s", number_of(s->address), s->why.c_str());
        std::printf("\n");
    }
}

struct Functions { const char* abi; const Sequence* list; size_t count; unsigned instructions, different; };

void compare(const std::string& folder, const Functions& guest, const Side& plain, const Side& fast) {
    const char* const abi = guest.abi;
    std::vector<uint8_t> image(1 << 20);
    std::FILE* const file = std::fopen((folder + "/" + abi + ".bin").c_str(), "rb");
    const size_t bytes = file ? std::fread(image.data(), 1, image.size(), file) : 0;
    if (file) std::fclose(file);
    CHECK(bytes > 0);
    CHECK(guest.different >= 180);
    const uint64_t base = reinterpret_cast<uint64_t>(image.data());
    *plain.module.image = *fast.module.image = base;
    g_system_v = std::strcmp(abi, "sysv") == 0;
    static const uint64_t host = x64::add_host(&twist, "twist");
    const char* const text = std::getenv("NUE_X64_ROUNDS");
    const int rounds = text ? std::atoi(text) : 1000;
    std::vector<State> starts(size_t(rounds), State{}), expected(size_t(rounds), State{});
    State ours{};
    Random random{0xA4093822299F31D0ull};
    int runs = 0, traps = 0, wrong = 0;
    for (size_t n = 0; n < guest.count; ++n) {
        const Sequence& f = guest.list[n];
        CHECK(x64::add_image(plain.name, base, bytes, plain.module.functions, *plain.module.function_count));
        g_running = {plain.name, f.rva, 0, base, nullptr};
        for (int i = 0; i < rounds; ++i) {
            g_running.state = i;
            prepare(random, starts[size_t(i)], host);
            run(base + f.rva, starts[size_t(i)], expected[size_t(i)]);
        }
        x64::remove_image(base);
        CHECK(x64::add_image(fast.name, base, bytes, fast.module.functions, *fast.module.function_count));
        g_running = {fast.name, f.rva, 0, base, nullptr};
        for (int i = 0; i < rounds; ++i) {
            g_running.state = i;
            const State& theirs = expected[size_t(i)];
            run(base + f.rva, starts[size_t(i)], ours);
            ++runs;
            traps += theirs.trapped;
            int where = 0;
            const char* const what = difference(ours, theirs, f.flags, where);
            if (!what) continue;
            ++wrong;
            std::printf("  FAIL %s+%x (%s), state %d: %s %d\n", abi, f.rva, f.what, i, what, where);
            print_difference(ours, theirs, what, where);
            if (wrong <= 2) print_code(folder, fast.name, f.rva);
            break;                                     // one state of a function is enough
        }
        x64::remove_image(base);
    }
    CHECK_EQ(wrong, 0);
    CHECK(traps > 0 && traps < runs);                   // some of both
    std::printf("%s: %zu functions, %u instructions, %u different ones, %d runs, %d of them to a trap, %d functions wrong. ",
                abi, guest.count, guest.instructions, guest.different, runs, traps, wrong);
    std::printf("Compared with the ordinary translation\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    std::signal(SIGSEGV, &crashed);
    const std::string folder = argv[1];
    compare(folder, {"sysv", k_sysv, std::size(k_sysv), k_sysv_instructions, k_sysv_different},
            {plain_sysv_module, "plain_sysv"}, {fast_sysv_module, "fast_sysv"});
    compare(folder, {"win64", k_win64, std::size(k_win64), k_win64_instructions, k_win64_different},
            {plain_win64_module, "plain_win64"}, {fast_win64_module, "fast_win64"});
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
