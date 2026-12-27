// The recompiled code of every instruction of Ext::Base and Ext::Paired against pureikyubu's interpreter of the Gekko, which nobody of this project wrote: the same
// registers and the same memory for both, and afterwards all registers and all memory compared. Where they differ, differences.cpp has to know it, and the recompiled
// code has to do what is defined there; anything else is a failure.
#include "guest.h"
#include "conformance/gekko/differences.hpp"
#include "conformance/gekko/reference.hpp"
#include "conformance/gekko/states.hpp"
#include "conformance/gekko/words.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <cstdio>
#include <set>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
#if defined(NUE_CONFORMANCE_EXACT)
constexpr bool kExact = true;
#else
constexpr bool kExact = false;
#endif
constexpr uint32_t kStates = 300;

// ---- the recompiled side
struct Guest {
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext ctx;
    uint32_t bridge[kBridgeSprCount] = {};
    uint32_t event = kNoEvent;
};
Guest* g_guest;

uint32_t& bridge_spr(uint32_t spr) {
    for (uint32_t n = 0; n < kBridgeSprCount; ++n) if (kBridgeSprs[n] == spr) return g_guest->bridge[n];
    fatal("SPR %u is asked of the bridge", spr);
}
void set_hooks(PPCHooks<PPCContext>& h) {
    h.syscall = [](PPCContext&, uint8_t*) { g_guest->event = kSystemCall; };
    h.trap = [](PPCContext&, uint32_t) { g_guest->event = kTrap; };
    h.timebase = [](PPCContext&) { return uint64_t(kTimeHigh) << 32 | kTimeLow; };
    h.mfspr = [](PPCContext&, uint32_t spr) { return bridge_spr(spr); };
    h.mtspr = [](PPCContext&, uint32_t spr, uint32_t value) { bridge_spr(spr) = value; };
}

PPCCRRegister& cr_field(PPCContext& c, uint32_t n) {
    PPCCRRegister* const fields[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    return *fields[n];
}
void put(const State& s, const uint8_t* memory) {
    PPCContext& c = g_guest->ctx;
    for (uint32_t n = 0; n < 32; ++n) {
        c.r[n].u64 = 0xA5A5A5A500000000ull | s.r[n];                    // the upper halves have no meaning on this processor, and must have none
        c.f[n].u64 = s.f[n][0];
        c.f[n].ps1_u64 = s.f[n][1];
    }
    for (uint32_t n = 0; n < 8; ++n) cr_field(c, n).set(s.cr >> (28 - 4 * n));
    c.xer.set(s.xer);
    c.lr = s.lr;
    c.ctr.u64 = 0x5A5A5A5A00000000ull | s.ctr;
    c.msr = s.msr;
    c.hid2 = s.hid2;
    for (uint32_t n = 0; n < 8; ++n) c.gqr[n] = s.gqr[n];
    c.srr0 = s.srr[0];
    c.srr1 = s.srr[1];
    for (uint32_t n = 0; n < 4; ++n) c.sprg[n] = s.sprg[n];
    for (uint32_t n = 0; n < kBridgeSprCount; ++n) g_guest->bridge[n] = s.bridge[n];
    c.reserved_bytes = s.reserved ? 4 : 0;
    c.reserved_address = s.reserved_address;
    if (s.reserved) std::memcpy(&c.reserved.u32, memory + s.reserved_address, 4);
    g_guest->event = kNoEvent;
    ppc_write_fpscr(c, s.fpscr, ~0u);                                   // the host's mode, for the interpreter too
}
State get() {
    PPCContext& c = g_guest->ctx;
    State s;
    for (uint32_t n = 0; n < 32; ++n) {
        s.r[n] = c.r[n].u32;
        s.f[n][0] = c.f[n].u64;
        s.f[n][1] = c.f[n].ps1_u64;
    }
    for (uint32_t n = 0; n < 8; ++n) s.cr |= cr_field(c, n).get() << (28 - 4 * n);
    s.xer = c.xer.get();
    s.fpscr = ppc_read_fpscr(c);
    s.lr = uint32_t(c.lr);
    s.ctr = c.ctr.u32;
    s.msr = c.msr;
    s.hid2 = c.hid2;
    for (uint32_t n = 0; n < 8; ++n) s.gqr[n] = c.gqr[n];
    s.srr[0] = c.srr0;
    s.srr[1] = c.srr1;
    for (uint32_t n = 0; n < 4; ++n) s.sprg[n] = c.sprg[n];
    for (uint32_t n = 0; n < kBridgeSprCount; ++n) s.bridge[n] = g_guest->bridge[n];
    s.reserved = c.reserved_bytes != 0;
    s.reserved_address = c.reserved_address;
    s.event = g_guest->event;
    return s;
}

// ---- both sides
// What the function around the instruction does after it: words.hpp has its code. `next` is where the instruction itself goes.
void rest_of_the_function(const tool::Insn& i, uint32_t next, State& s) {
    const bool taken = next != i.address + 4;
    if (taken && (i.link() || i.op == tool::Op::bcctr)) ++s.r[4];       // through `landing`
    if (!taken || i.link()) ++s.r[3];
}

bool same_registers(const State& a, const State& b, uint32_t to, const Match (&match)[2]) {
    for (uint32_t n = 0; n < 32; ++n) {
        if (a.r[n] != b.r[n]) return false;
        for (uint32_t h = 0; h < 2; ++h) {
            if (a.f[n][h] == b.f[n][h] || (n == to && match[h] == Match::Nothing)) continue;
            if (n != to || match[h] != Match::AnyNaN || !is_nan(b.f[n][h])) return false;
        }
    }
    for (uint32_t n = 0; n < 8; ++n) if (a.gqr[n] != b.gqr[n]) return false;
    for (uint32_t n = 0; n < 4; ++n) if (a.sprg[n] != b.sprg[n] || a.bridge[n] != b.bridge[n]) return false;
    return a.cr == b.cr && a.xer == b.xer && a.fpscr == b.fpscr && a.lr == b.lr && a.ctr == b.ctr && a.msr == b.msr && a.hid2 == b.hid2 && a.srr[0] == b.srr[0] && a.srr[1] == b.srr[1] &&
        a.reserved == b.reserved && (!a.reserved || a.reserved_address == b.reserved_address) && a.event == b.event;
}
constexpr Match kBits[2] = {Match::Bits, Match::Bits};

void show(const char* what, uint64_t before, uint64_t reference, uint64_t defined, uint64_t found) {
    if (reference != found || defined != found)
        std::printf("       %-6s before %016llx, pureikyubu %016llx, defined %016llx, found %016llx\n", what, (unsigned long long)before, (unsigned long long)reference,
                    (unsigned long long)defined, (unsigned long long)found);
}
void report(const tool::Insn& i, const char* why, const State& before, const State& reference, const State& defined, const State& found) {
    ++nue_test::failures();
    static std::set<tool::Op> shown;                                    // one of each kind: a mistake turns up a thousand times
    static int all;
    if (!shown.insert(i.op).second && ++all > 20) return;
    std::printf("  FAIL %s (%s), fpscr %08x, xer %08x, cr %08x\n", text(i).c_str(), why, before.fpscr, before.xer, before.cr);
    for (const uint32_t n : {i.ra(), i.rb(), i.rc()}) std::printf("       r%u %08x, f%u %016llx %016llx\n", n, before.r[n], n, (unsigned long long)before.f[n][0], (unsigned long long)before.f[n][1]);
    char name[16];
    for (uint32_t n = 0; n < 32; ++n) {
        std::snprintf(name, sizeof name, "r%u", n);
        show(name, before.r[n], reference.r[n], defined.r[n], found.r[n]);
        for (uint32_t h = 0; h < 2; ++h) {
            std::snprintf(name, sizeof name, "f%u.%u", n, h);
            show(name, before.f[n][h], reference.f[n][h], defined.f[n][h], found.f[n][h]);
        }
    }
    for (uint32_t n = 0; n < 8; ++n) { std::snprintf(name, sizeof name, "gqr%u", n); show(name, before.gqr[n], reference.gqr[n], defined.gqr[n], found.gqr[n]); }
    for (uint32_t n = 0; n < 4; ++n) { std::snprintf(name, sizeof name, "sprg%u", n); show(name, before.sprg[n], reference.sprg[n], defined.sprg[n], found.sprg[n]); }
    for (uint32_t n = 0; n < 4; ++n) { std::snprintf(name, sizeof name, "spr%u", kBridgeSprs[n]); show(name, before.bridge[n], reference.bridge[n], defined.bridge[n], found.bridge[n]); }
    show("cr", before.cr, reference.cr, defined.cr, found.cr);
    show("xer", before.xer, reference.xer, defined.xer, found.xer);
    show("fpscr", before.fpscr, reference.fpscr, defined.fpscr, found.fpscr);
    show("lr", before.lr, reference.lr, defined.lr, found.lr);
    show("ctr", before.ctr, reference.ctr, defined.ctr, found.ctr);
    show("msr", before.msr, reference.msr, defined.msr, found.msr);
    show("hid2", before.hid2, reference.hid2, defined.hid2, found.hid2);
    show("srr0", before.srr[0], reference.srr[0], defined.srr[0], found.srr[0]);
    show("srr1", before.srr[1], reference.srr[1], defined.srr[1], found.srr[1]);
    show("lwarx", before.reserved, reference.reserved, defined.reserved, found.reserved);
    show("event", before.event, reference.event, defined.event, found.event);
}

const GekkoWords& list() { static const GekkoWords l; return l; }
tool::Insn insn(size_t n) { return tool::decode(list().words[n], word_function(n), tool::profile(Cpu::Gekko)); }

struct Try {
    State before, reference, found;
    uint8_t given[kMemoryBytes] = {}, reference_memory[kMemoryBytes], found_memory[kMemoryBytes];
    uint32_t ea = 0;
    Outcome outcome;
};
// The interpreter divides as C++ does, and that stops the program for this one. It gets the answer that it has for a divisor of 0.
bool stops_the_host(const tool::Insn& i, const State& s) { return i.op == tool::Op::divw && s.r[i.ra()] == 0x80000000u && s.r[i.rb()] == 0xFFFFFFFFu; }

void run_both(Try& t, const tool::Insn& i, const tool::Insn& other) {
    put(t.before, t.given);
    t.reference = t.before;
    std::memcpy(t.reference_memory, t.given, kMemoryBytes);
    if (stops_the_host(other, t.before)) t.outcome = {true, false, i.address + 4};
    else t.outcome = run_reference(other.word, i.address, t.reference, t.reference_memory);
    std::memcpy(t.found_memory, t.given, kMemoryBytes);
    ppc_call(g_guest->ctx, t.found_memory, i.address);
    t.found = get();
    ppc_write_fpscr(g_guest->ctx, 0, ~0u);                              // the host as the test itself wants it
}

TEST_CASE(against_pureikyubu) {
    static Try t;
    static uint8_t defined_memory[kMemoryBytes];
    States states(kExact);
    size_t runs = 0, agreed = 0;
    for (size_t n = 0; n < list().words.size(); ++n) {
        const tool::Insn i = insn(n);
        CHECK(i.op != tool::Op::invalid);
        CHECK(g_guest->table.find(i.address) != g_guest->table.miss());
        for (uint32_t round = 0; round < kStates; ++round) {
            t.before = State{};
            t.ea = states.make(i, t.before, t.given);
            run_both(t, i, i);
            ++runs;
            ++nue_test::checks();
            if (!t.outcome.known || t.outcome.outside) {
                ++nue_test::failures();
                std::printf("  pureikyubu does not run %s\n", text(i).c_str());
                break;
            }
            State expected = t.reference;
            rest_of_the_function(i, t.outcome.next, expected);
            if (same_registers(expected, t.found, 32, kBits) && !std::memcmp(t.reference_memory, t.found_memory, kMemoryBytes)) { ++agreed; continue; }
            const Seen seen{i, t.before, t.reference, t.outcome.next, t.ea, kExact};
            const char* why = "nobody expects a difference";
            for (Difference& d : accepted_differences()) {
                if (!d.applies(seen)) continue;
                std::memcpy(defined_memory, t.given, kMemoryBytes);
                Definition definition{t.reference, defined_memory};
                why = "neither pureikyubu nor the definition";
                if (!d.define(seen, definition)) { why = "no definition"; break; }
                expected = definition.after;
                rest_of_the_function(i, t.outcome.next, expected);
                if (same_registers(expected, t.found, i.rd(), definition.match) && !std::memcmp(defined_memory, t.found_memory, kMemoryBytes)) { ++d.count; why = nullptr; }
                break;
            }
            if (why) report(i, why, t.before, t.reference, expected, t.found);
        }
    }
    std::printf("  %zu instructions, %zu runs, %zu of them with the same result\n", list().words.size(), runs, agreed);
    CHECK(list().words.size() > 2000 && runs == list().words.size() * kStates);
    CHECK(agreed * 10 > runs * 7);
    for (const Difference& d : accepted_differences()) {
        std::printf("  %7d times: %s\n", d.count, d.instructions);
        CHECK(d.count > 0 || (d.exact_only && !kExact));                // an entry that explains nothing any more has to go
    }
}

// Every instruction of the two groups is in the list, or words.hpp says why not.
TEST_CASE(nothing_is_left_out) {
    std::set<tool::Op> compared;
    for (size_t n = 0; n < list().words.size(); ++n) compared.insert(insn(n).op);
    size_t left_out = 0;
    for (size_t n = 1; n < size_t(tool::Op::count); ++n) {
        const tool::Op op = tool::Op(n);
        const tool::Ext ext = tool::info(op).ext;
        if ((ext != tool::Ext::Base && ext != tool::Ext::Paired) || compared.contains(op)) continue;
        ++left_out;
        const char* why = not_compared(op, 0);
        CHECK(why != nullptr);
        std::printf("  not compared: %s (%s)\n", tool::info(op).name, why ? why : "?");
    }
    std::printf("  %zu instructions compared, %zu not\n", compared.size(), left_out);
    CHECK_EQ(compared.size() + left_out, size_t(184 + 38));
}

// The code of an instruction against the interpreter with the next one of the list, which has to be noticed: as a rule a form with a dot, other operands, or a relative.
TEST_CASE(neighbours_differ) {
    static Try t;
    States states(false);
    size_t pairs = 0, told_apart = 0;
    for (size_t n = 0; n + 1 < list().words.size(); ++n) {
        const tool::Insn i = insn(n), other = insn(n + 1);
        if (i.word == other.word || is_branch(i.op) || is_branch(other.op) || i.op == tool::Op::isync || i.op == tool::Op::eieio || i.op == tool::Op::sync) continue;
        ++pairs;
        bool differs = false;
        for (uint32_t round = 0; round < 60 && !differs; ++round) {
            t.before = State{};
            states.make(i, t.before, t.given);
            run_both(t, i, other);
            State expected = t.reference;
            rest_of_the_function(i, i.address + 4, expected);
            differs = t.outcome.outside || !same_registers(expected, t.found, 32, kBits) || std::memcmp(t.reference_memory, t.found_memory, kMemoryBytes);
        }
        told_apart += differs;
        if (!differs && pairs - told_apart < 30) std::printf("  alike: %s and %s\n", text(i).c_str(), text(other).c_str());
    }
    std::printf("  %zu of %zu neighbours told apart\n", told_apart, pairs);
    CHECK(told_apart * 100 >= pairs * 90);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Program program;
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    static Guest guest;
    g_guest = &guest;
    set_hooks(guest.hooks);
    ppc_add_module(guest.table, guest_module);
    ppc_clear(guest.ctx, guest.table, guest.hooks);
    CHECK_EQ(guest_module.code_hash, code_hash(program));
    RUN(against_pureikyubu);
    RUN(nothing_is_left_out);
    RUN(neighbours_differ);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
