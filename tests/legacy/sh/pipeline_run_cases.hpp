// Every instruction of pipeline_cases.hpp, translated, against the model of pipeline_model.hpp: from sixteen states each, on numbers and on memory, main memory and devices. Compared are all registers, every access to a
// device in its order, main memory, where the function returns to, and the time it took. CASES_FILE: the guest's .nshp.
#pragma once

#include "pipeline_machine.hpp"
#include "pipeline_memory.hpp"
#include "pipeline_model.hpp"

#include <algorithm>

using namespace nue::legacy::sh::test;

namespace {

constexpr Profile kProfile = SH_PROFILE;
constexpr uint32_t kRam = ram_of(kProfile), kWindow = kRam + kData, kWindowBytes = 0x1000;

struct Touch {
    uint32_t address, value;
    unsigned bytes;
    bool write;
    bool operator==(const Touch&) const = default;
};
// What a device answers: a number that depends on the address and on nothing else.
uint32_t noise(uint32_t address, unsigned bytes) {
    uint32_t v = address * 0x9E3779B1u + bytes * 0x85EBCA77u;
    v = (v ^ v >> 15) * 0xC2B2AE3Du;
    v ^= v >> 13;
    return bytes == 4 ? v : v & ((1u << 8 * bytes) - 1);
}
uint32_t read_bytes(const uint8_t* p, unsigned bytes) {
    uint32_t v = 0;
    for (unsigned i = 0; i < bytes; ++i) v = v << 8 | p[kProfile == Profile::sh2 ? i : bytes - 1 - i];
    return v;
}
void write_bytes(uint8_t* p, uint32_t v, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) p[kProfile == Profile::sh2 ? bytes - 1 - i : i] = uint8_t(v >> 8 * i);
}

class Random {
public:
    uint32_t bits() { state_ ^= state_ << 13; state_ ^= state_ >> 17; state_ ^= state_ << 5; return state_; }
    uint32_t number() {                                            // one in four at an edge
        static constexpr uint32_t edges[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFE0, 0xFFFFFFFE, 0xFFFFFFFF};
        const uint32_t v = bits();
        return v & 3 ? bits() : edges[v >> 8 & 15];
    }
private:
    uint32_t state_ = 0x2545F491;
};

unsigned complaints = 0;
bool same(const Case& c, unsigned run, const char* what, uint64_t got, uint64_t expected) {
    if (got == expected) return true;
    if (++complaints <= 40)
        std::printf("  %s n=%u m=%u raw=%u%s, run %u: %s is %llX, and not %llX\n", isa::row(c.op).name, c.n, c.m, c.raw, c.slot ? " in a slot" : "", run, what, (unsigned long long)got, (unsigned long long)expected);
    return false;
}

TEST_CASE(every_instruction) {
    PipelineMachine g(CASES_FILE, cases_module, kRamBytes, kRam + kStack);
    const std::vector<Case> cases = all_cases(kProfile, program_of(kProfile));
    CHECK(cases.size() * kCaseBytes == g.program.sections[0].bytes.size());
    Random random;
    for (uint32_t i = 0; i < kWindowBytes; ++i) g.memory[kData + i] = uint8_t(random.bits() >> 7);
    std::vector<uint8_t> memory = g.memory;                        // the model's own
    std::vector<Touch> touched, expected;
    g.host.device_read = [&](uint32_t address, unsigned bytes) -> uint64_t { const uint32_t v = noise(address, bytes); touched.push_back({address, v, bytes, false}); return v; };
    g.host.device_write = [&](uint32_t address, uint64_t value, unsigned bytes) { touched.push_back({address, uint32_t(value), bytes, true}); };
    // The memory that both have, in either view, and devices everywhere else.
    const auto place = [&](uint32_t address) -> uint8_t* {
        for (uint32_t view : {0u, kUncached}) if (address - view - kRam < kRamBytes) return memory.data() + (address - view - kRam);
        return nullptr;
    };
    Model model;
    model.read = [&](uint32_t address, unsigned bytes) {
        if (const uint8_t* p = place(address)) return read_bytes(p, bytes);
        const uint32_t v = noise(address, bytes);
        expected.push_back({address, v, bytes, false});
        return v;
    };
    model.write = [&](uint32_t address, uint32_t value, unsigned bytes) {
        const uint32_t v = bytes == 4 ? value : value & ((1u << 8 * bytes) - 1);
        if (uint8_t* p = place(address)) write_bytes(p, v, bytes);
        else expected.push_back({address, v, bytes, true});
    };

    std::set<Op> rows;
    unsigned wrong = 0;
    for (const Case& c : cases) {
        rows.insert(c.op);
        const uint32_t flags = isa::row(c.op).flags;
        const bool relative = (flags & isa::kPcRelative) != 0, addresses = (flags & (isa::kLoad | isa::kStore)) != 0 && !relative;
        // Where nothing but devices is, for registers and for the sum of two of them.
        const uint32_t top = kProfile == Profile::sh4 ? 0x10000000u : 0x40000000u;
        for (unsigned run = 0; run < 16; ++run) {
            const auto any = [&] { return addresses ? (run & 1 ? kWindow + 0x800 + (random.bits() & 0x3FC) : (random.number() & 0x0FFFFFFFu) | top) : random.number(); };
            for (uint32_t& r : model.r) r = any();
            if (addresses && (run & 3) == 3) model.r[0] = random.bits() & 0x7C;                     // so that @(R0,Rn) is memory too
            for (uint32_t& r : model.bank) r = random.number();
            model.gbr = any();
            model.pr = (random.number() & 0x0FFFFFFCu) | top;
            model.vbr = random.number();
            model.ssr = random.number();
            model.spc = random.number();
            model.sgr = random.number();
            model.dbr = random.number();
            model.sr = random.bits() & sr_bits(kProfile);
            model.mach = random.number();
            model.macl = random.number();
            if (c.op == Op::mac_l && (model.sr & kSrS)) model.mach = uint32_t(int32_t(int16_t(model.mach)));      // a sum of 48 bits, as a program that saturates has it

            Context& ctx = g.ctx;
            for (unsigned i = 0; i < 16; ++i) ctx.r[i] = model.r[i];
            for (unsigned i = 0; i < 8; ++i) ctx.bank[i] = model.bank[i];
            ctx.pr = model.pr; ctx.gbr = model.gbr; ctx.vbr = model.vbr; ctx.ssr = model.ssr; ctx.spc = model.spc; ctx.sgr = model.sgr; ctx.dbr = model.dbr; ctx.mach = model.mach; ctx.macl = model.macl;
            ctx.sr = model.sr & ~kSrSeparate;
            ctx.t = model.sr & 1; ctx.s = model.sr >> 1 & 1; ctx.q = model.sr >> 8 & 1; ctx.m = model.sr >> 9 & 1;
            ctx.pc = c.address;
            touched.clear();
            expected.clear();
            g.host.cached.clear();
            const uint64_t before = ctx.cycles;
            const uint32_t line = model.r[c.n];
            g.host.table.once(ctx, g.base());                      // one function, wherever it returns to

            const uint32_t returns_to = model.pr;
            if (!model.run(c, c.slot && relative ? returns_to - 2 : c.address, kProfile)) { std::printf("  the model does not know %s\n", isa::row(c.op).name); ++wrong; break; }
            const uint32_t to = c.slot ? returns_to : model.pr;    // a slot that writes PR is too late

            bool good = same(c, run, "pc", ctx.pc, to);
            for (unsigned i = 0; i < 16; ++i) { char name[8]; std::snprintf(name, sizeof name, "r%u", i); good &= same(c, run, name, ctx.r[i], model.r[i]); }
            for (unsigned i = 0; i < 8; ++i) good &= same(c, run, "a banked register", ctx.bank[i], model.bank[i]);
            good &= same(c, run, "sr", ctx.sr | ctx.m << 9 | ctx.q << 8 | ctx.s << 1 | ctx.t, model.sr);
            const struct { const char* name; uint32_t got, expected; } others[] = {{"pr", ctx.pr, model.pr}, {"gbr", ctx.gbr, model.gbr}, {"vbr", ctx.vbr, model.vbr}, {"ssr", ctx.ssr, model.ssr}, {"spc", ctx.spc, model.spc},
                                                                                  {"sgr", ctx.sgr, model.sgr}, {"dbr", ctx.dbr, model.dbr}, {"mach", ctx.mach, model.mach}, {"macl", ctx.macl, model.macl}};
            for (const auto& o : others) good &= same(c, run, o.name, o.got, o.expected);
            good &= same(c, run, "the number of accesses to devices", touched.size(), expected.size());
            for (size_t i = 0; i < touched.size() && i < expected.size(); ++i) if (!(touched[i] == expected[i])) {
                good &= same(c, run, "the address of an access", touched[i].address, expected[i].address);
                good &= same(c, run, "the number of an access", touched[i].value, expected[i].value);
                good &= same(c, run, "the width of an access", touched[i].bytes, expected[i].bytes) && touched[i].write == expected[i].write;
            }
            if (std::memcmp(&g.memory[kData], &memory[kData], kWindowBytes) != 0) {
                good = same(c, run, "main memory", 1, 0);
                std::copy_n(memory.begin() + kData, kWindowBytes, g.memory.begin() + kData);
            }
            const bool product = c.op == Op::mac_l || c.op == Op::mac_w || c.op == Op::mul_l || c.op == Op::muls_w || c.op == Op::mulu_w || c.op == Op::dmuls_l || c.op == Op::dmulu_l;
            good &= same(c, run, "the time", ctx.cycles - before, (c.slot ? 1u : 2u) + (product ? 2u : 1u));
            if (c.op == Op::ocbi || c.op == Op::ocbp || c.op == Op::ocbwb) {
                const CacheOp op = c.op == Op::ocbi ? CacheOp::invalidate : c.op == Op::ocbp ? CacheOp::purge : CacheOp::write_back;
                good &= same(c, run, "what the cache is told", g.host.cached.size() == 1 && g.host.cached[0].first == line && g.host.cached[0].second == op, 1);
            }
            wrong += !good;
        }
    }
    CHECK_EQ(wrong, 0u);
    // Every row of the table that has no test of its own: jumps, trapa, sleep, pref; floating point.
    unsigned missing = 0;
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const isa::Row& row = isa::row(Op(o));
        if (row.level > (kProfile == Profile::sh4 ? 4 : 2) || (row.flags & (isa::kBranch | isa::kFpu)) || Op(o) == Op::trapa || Op(o) == Op::sleep || Op(o) == Op::pref) continue;
        if (!rows.count(Op(o))) { std::printf("  no case for %s\n", row.name); ++missing; }
    }
    CHECK_EQ(missing, 0u);
    std::printf("  %zu instructions in %zu functions\n", rows.size(), cases.size());
}

}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
