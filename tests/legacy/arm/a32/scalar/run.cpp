// Runs every case of cases.hpp on the code that the recompiler made of it, and every condition over pairs of edges against what the condition means.
#include "cases.hpp"
#include "v4.h"
#include "v5.h"
#include "v6.h"

#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::arm;
using namespace scalar;

static_assert(kReturn == kA32HostKey);

struct Machine {
    Program program;
    A32Code code;
    A32Host host = a32_default_host();
    A32Core core{host};
    A32Context& c = core.c;
    std::vector<uint8_t> page = std::vector<uint8_t>(kA32PageBytes);
    std::vector<uint8_t*> pages = std::vector<uint8_t*>(kA32Pages);
    std::unique_ptr<ArenaMemory> arena;
    uint8_t* base = nullptr;                            // of the flat model
    uint8_t* data = nullptr;                            // kData on the host

    bool open(const std::filesystem::path& folder, const A32Module& module) {
        std::string error;
        CHECK(load(folder / module.name, program, &error));
        CHECK_EQ(module.code_hash, code_hash(program));
        code.attach(module);
        c.code = &code;
        host.svc = [](A32Context& g, uint8_t*, uint32_t number) { g.r[0] = number; };
        host.coprocessor_read = [](A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { return 0xA8000000 | cp << 20 | op1 << 16 | crn << 8 | crm << 4 | op2; };
        host.coprocessor_write = [](A32Context& g, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t op2, uint32_t v) { g.r[5] = v + op2; };
        const uint32_t start = kData & ~(kA32PageBytes - 1);
        if (program.isa == Isa::V6K) {
            ArenaConfig config;
            config.arena_size = 0x40000000;
            config.alloc_begin = 0x20000000;
            config.alloc_end = 0x30000000;
            arena = ArenaMemory::create(config);
            CHECK(arena && arena->commit(start, 0x10000, kPageReadWrite) == NUE_OK);
            if (!arena) return false;
            base = arena->base();
            data = base + kData;
        } else {
            pages[start >> kA32PageShift] = page.data();
            c.read_pages = c.write_pages = pages.data();
            data = page.data() + (kData - start);
        }
        return true;
    }
    uint32_t key(const std::string& name) const {
        for (const Function& f : program.functions) if (f.name == name) return uint32_t(f.address);
        std::printf("  no function %s\n", name.c_str());
        CHECK(false);
        return 0;
    }
    void flags(const std::string& set) {
        const auto has = [&](char f) { return uint32_t(set.find(f) != std::string::npos); };
        c.n = has('N'); c.z = has('Z'); c.c = has('C'); c.v = has('V'); c.q = has('Q');
    }
    std::string flags() const { return std::string(c.n ? "N" : "") + (c.z ? "Z" : "") + (c.c ? "C" : "") + (c.v ? "V" : "") + (c.q ? "Q" : ""); }
    bool run(uint32_t key) {
        c.mode = kModeSystem;
        const bool arrived = a32_run(c, base, key, kReturn);
        return arrived && c.depth == 0 && !c.leaving && c.n <= 1 && c.z <= 1 && c.c <= 1 && c.v <= 1 && c.q <= 1;
    }
};

static void all_cases(Machine& m, uint32_t cpu) {
    size_t count = 0;
    for (const Case& k : cases(cpu)) {
        A32Context& c = m.c;
        uint32_t want[15];
        for (int n = 0; n < 15; ++n) c.r[n] = want[n] = size_t(n) < k.in.size() ? k.in[size_t(n)] : at_start(n);
        uint8_t memory[kDataBytes];
        for (uint32_t n = 0; n < kDataBytes; ++n) memory[n] = m.data[n] = uint8_t(0x80 + n);
        m.flags(k.flags);
        const uint32_t key = m.key(k.name), place = key & ~1u;
        for (const Want& w : k.out) want[w.where] = w.value + (w.place ? place : 0);
        for (const Want& w : k.stored) { const uint32_t v = w.value + (w.place ? place : 0); std::memcpy(memory + w.where, &v, 4); }

        const int failures = nue_test::failures();
        CHECK(m.run(key));
        const std::string flags = m.flags();
        CHECK_STR(flags.c_str(), k.flags_out.c_str());
        for (int n = 0; n < 15; ++n) if (c.r[n] != want[n]) { std::printf("  r%d is %08x and not %08x\n", n, c.r[n], want[n]); CHECK(c.r[n] == want[n]); }
        for (uint32_t n = 0; n < kDataBytes; ++n) if (m.data[n] != memory[n]) { std::printf("  byte %x is %02x and not %02x\n", n, m.data[n], memory[n]); CHECK(m.data[n] == memory[n]); }
        if (nue_test::failures() != failures) std::printf("  ... in %s\n", k.name.c_str());
        ++count;
    }
    std::printf("%zu cases\n", count);
}

struct Stopped { A32Stop why = A32Stop::NoFunction; uint32_t address = 0, what = 0; int times = 0; };
static Stopped g_stopped;
static void all_refusals(Machine& m, uint32_t cpu) {
    m.host.stop = [](A32Context& c, A32Stop why, uint32_t address, uint32_t what) {
        g_stopped = {why, address, what, g_stopped.times + 1};
        a32_leave(c);                                                       // a console does not come back from here; this one ends the guest
    };
    for (const Refusal& r : refusals(cpu)) {
        const uint32_t key = m.key(r.name);
        g_stopped = {};
        CHECK(!a32_run(m.c, m.base, key, kReturn));
        a32_stay(m.c);
        uint32_t word = 0;
        const std::span<const uint8_t> bytes = m.program.bytes(key & ~1u, r.thumb ? 2 : 4);
        std::memcpy(&word, bytes.data(), bytes.size());
        CHECK(g_stopped.times == 1 && g_stopped.why == A32Stop::Undefined && g_stopped.address == (key & ~1u) && g_stopped.what == word);
    }
}

// What a condition says about the two numbers that were compared, in the words of the manual. `result` and the sums are of the instruction that set the flags.
static bool holds(const Question& q, uint32_t a, uint32_t b, bool carry, bool overflow) {
    uint32_t result = 0;
    int64_t exact = 0;                                                      // the signed result without the limit of 32 bits
    bool logical = false;
    switch (q.kind) {
        case Asks::Cmp: case Asks::Subs: result = a - b; exact = int64_t(int32_t(a)) - int32_t(b); carry = a >= b; break;
        case Asks::Cmn: result = a + b; exact = int64_t(int32_t(a)) + int32_t(b); carry = uint64_t(a) + b >= 0x100000000ull; break;
        case Asks::Tst: case Asks::Ands: result = a & b; logical = true; break;
        case Asks::Teq: result = a ^ b; logical = true; break;
        case Asks::Muls: result = a * b; logical = true; break;
    }
    const bool negative = result & 0x80000000, zero = result == 0;
    if (!logical) overflow = exact != int32_t(result);
    const bool less = logical ? negative != overflow : exact < 0;           // for a sum or a difference the exact sign is what N and V say together
    switch (q.cond) {
        case EQ: return zero;
        case NE: return !zero;
        case CS: return carry;
        case CC: return !carry;
        case MI: return negative;
        case PL: return !negative;
        case VS: return overflow;
        case VC: return !overflow;
        case HI: return carry && !zero;
        case LS: return !carry || zero;
        case GE: return !less;
        case LT: return less;
        case GT: return !less && !zero;
        default: return less || zero;
    }
}
static void all_questions(Machine& m) {
    static constexpr uint32_t kEdges[] = {0, 1, 2, 5, 0x7FFFFFFE, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xAAAAAAAA, 0xFFFFFFFE, 0xFFFFFFFF};
    for (const Question& q : questions()) {
        const uint32_t key = m.key(q.name);
        int wrong = 0;
        for (const uint32_t a : kEdges) {
            for (const uint32_t b : kEdges) {
                for (const uint32_t before : {0u, 1u, 2u, 3u}) {            // C and V, which a logical instruction leaves
                    A32Context& c = m.c;
                    for (int n = 0; n < 15; ++n) c.r[n] = at_start(n);
                    c.r[0] = a;
                    c.r[1] = b;
                    c.n = c.z = 0;
                    c.c = before & 1;
                    c.v = before >> 1;
                    const uint32_t want = holds(q, a, b, before & 1, before >> 1);
                    wrong += !m.run(key) || c.r[3] != want || c.r[0] != a || c.r[1] != b;
                }
            }
        }
        if (wrong) std::printf("  %s: %d of %zu\n", q.name.c_str(), wrong, std::size(kEdges) * std::size(kEdges) * 4);
        CHECK_EQ(wrong, 0);
    }
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argv[2];
    Machine m;
    if (!m.open(argv[1], which == "v4" ? v4_module : which == "v5" ? v5_module : v6_module)) return 1;
    all_cases(m, which == "v4" ? kV4 : which == "v5" ? kV5 : kV6);
    all_refusals(m, which == "v4" ? kV4 : which == "v5" ? kV5 : kV6);
    all_questions(m);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
