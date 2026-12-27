// One program twice: translated by nue_sh_recomp, and interpreted. Each side has a processor, a memory and a host of its own, all alike, so that everything one of them did can be compared with what the other did: registers,
// main memory, time, and what the host was asked for, in its order. Whatever is not main memory is a device that answers with a number made from the address.
#pragma once

#include "interp_random.hpp"
#include "isa/isa.hpp"
#include "nue_legacy/sh/abi.hpp"
#include "nue_legacy/sh/function_table.hpp"
#include "nue_legacy/sh/interp/interpreter.hpp"
#include "nue_legacy/sh/program.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::sh::test {

struct Asked {
    enum What : uint8_t { read, write, cache, prefetch, sleep, trap } what = read;
    uint32_t address = 0, more = 0;                              // more: the width, the kind, the number of the trap
    uint64_t value = 0;                                          // or the time
    bool operator==(const Asked&) const = default;
};
inline constexpr uint64_t kNever = UINT64_MAX;

template <class M> class SingleHost final : public Host {
public:
    FunctionTable table{M::code_mask};
    std::vector<Asked> asked;
    std::vector<std::pair<uint32_t, uint64_t>> checkpoints;      // where, and when
    uint32_t trap_to = 0;                                        // where a trap sends the program; 0: it goes on
    uint64_t slice = 0;                                          // the processor stops this many cycles after each time that it went on; 0: never

    void run(Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override { table.enter(ctx, base); }          // otherwise ctx.pc stays where nobody is, and the test ends there
    void checkpoint(Context& ctx, uint8_t*) override {
        checkpoints.emplace_back(ctx.pc, ctx.cycles);
        ctx.yield_at = slice ? ctx.cycles + slice : kNever;
        if (slice) park(ctx);
    }
    void sleep(Context& ctx, uint8_t*) override { asked.push_back({Asked::sleep, ctx.pc, 0, ctx.cycles}); }
    void trapa(Context& ctx, uint8_t*, uint32_t pc, unsigned number) override {
        asked.push_back({Asked::trap, pc, number, uint64_t(ctx.pc) << 32 | uint32_t(ctx.cycles)});
        if (trap_to) ctx.pc = trap_to;
    }
    uint64_t read(Context&, uint32_t address, unsigned bytes) override {
        uint64_t v = (uint64_t(address) + bytes) * 0x9E3779B97F4A7C15ull;
        v = (v ^ v >> 31) >> (64 - 8 * bytes);
        asked.push_back({Asked::read, address, bytes, v});
        return v;
    }
    void write(Context&, uint32_t address, uint64_t value, unsigned bytes) override { asked.push_back({Asked::write, address, bytes, value}); }
    void prefetch(Context& ctx, uint8_t*, uint32_t address) override { asked.push_back({Asked::prefetch, address, 0, 0}); ctx.yield_at = 0; }          // as a transfer that ends at once
    void cache(Context&, uint32_t address, CacheOp op) override { asked.push_back({Asked::cache, address, uint32_t(op), 0}); }
};

template <class M> struct Side {
    std::vector<uint8_t> memory;
    SingleHost<M> host;
    Context ctx;
    explicit Side(size_t bytes) : memory(bytes) {}
    uint8_t* base() { return memory.data(); }
    void begin(const Context& state, uint32_t address) {
        ctx = state;
        ctx.pc = address;
        host.table.attach(ctx);
        ctx.host = &host;
        host.asked.clear();
        host.checkpoints.clear();
    }
};

// What of the time is compared. `checkpoints`: that they were made at the same places. `owed`: only that both have asked the host or have to ask it next, for what translated code does at its next label. `cycles`: nothing but
// the count.
enum class Time : uint8_t { checkpoints, owed, cycles };

template <class M, Profile P> class Both {
public:
    using Mistake = std::function<bool(const isa::Instruction& i, Context& ctx, uint8_t* base)>;

    Program program;
    Side<M> translated, interpreted;
    const interp::Interpreter interpreter{P, interp::make_access<M>()};
    Mistake mistake;                                             // runs an instruction in place of the interpreter, wrongly; false: not this one

    Both(const char* file, const CodeModule& module, size_t ram) : translated(ram), interpreted(ram) {
        std::string error;
        if (!Program::load_file(file, &program, &error)) { std::printf("  %s\n", error.c_str()); std::exit(1); }
        for (Side<M>* side : {&translated, &interpreted}) for (const ProgramSection& s : program.sections) std::copy(s.bytes.begin(), s.bytes.end(), side->memory.begin() + M::offset(s.address));
        for (uint32_t s = 0; s < module.section_count; ++s) translated.host.table.add(module.sections[s]);
    }

    void fill(uint32_t address, uint32_t bytes, Chance& chance) {
        for (uint32_t k = 0; k < bytes; ++k) translated.memory[M::offset(address) + k] = interpreted.memory[M::offset(address) + k] = uint8_t(chance.bits() >> 11);
    }

    // From `state` at `address` until the program leaves [address, address + bytes), on both sides.
    void run_inside(uint32_t address, uint32_t bytes, const Context& state, uint32_t trap_to = 0) {
        const auto inside = [&](const Context& ctx) { return ctx.pc - address < bytes; };
        translated.host.trap_to = interpreted.host.trap_to = trap_to;
        Context& a = translated.ctx;
        translated.begin(state, address);
        enter_guest(a);
        for (unsigned turn = 0; turn < 100 && inside(a); ++turn) translated.host.table.once(a, translated.base());
        leave_guest(a);

        Context& b = interpreted.ctx;
        interpreted.begin(state, address);
        enter_guest(b);
        for (unsigned steps = 0; steps < 1000 && inside(b); ++steps) {
            if (mistake && mistake(isa::decode(b.pc, load_memory<M, uint16_t>(interpreted.base(), b.pc), P), b, interpreted.base())) continue;
            interpreter.step(b, interpreted.base());
        }
        leave_guest(b);
    }

    // What is not the same; empty: nothing. Main memory is the same again afterwards.
    std::string difference(Time time) {
        std::string out;
        const Context &a = translated.ctx, &b = interpreted.ctx;
        const auto look = [&](const char* name, int index, uint64_t x, uint64_t y) {
            if (x == y || out.size() > 300) return;
            char text[96];
            std::snprintf(text, sizeof text, "%s", name);
            if (index >= 0) std::snprintf(text, sizeof text, "%s%d", name, index);
            char line[160];
            std::snprintf(line, sizeof line, "%s%s: translated %llX, interpreted %llX", out.empty() ? "" : "; ", text, static_cast<unsigned long long>(x), static_cast<unsigned long long>(y));
            out += line;
        };
        look("pc", -1, a.pc, b.pc);
        for (int k = 0; k < 16; ++k) look("r", k, a.r[k], b.r[k]);
        for (int k = 0; k < 8; ++k) look("bank ", k, a.bank[k], b.bank[k]);
        for (int k = 0; k < 16; ++k) look("fr", k, a.fr[k], b.fr[k]);
        for (int k = 0; k < 16; ++k) look("xf", k, a.xf[k], b.xf[k]);
        for (int k = 0; k < 16; ++k) look("sq", k, a.sq[k], b.sq[k]);
        const struct { const char* name; uint64_t a, b; } others[] = {
            {"pr", a.pr, b.pr}, {"gbr", a.gbr, b.gbr}, {"vbr", a.vbr, b.vbr}, {"mach", a.mach, b.mach}, {"macl", a.macl, b.macl}, {"T", a.t, b.t}, {"S", a.s, b.s}, {"Q", a.q, b.q}, {"M", a.m, b.m}, {"sr", a.sr, b.sr},
            {"ssr", a.ssr, b.ssr}, {"spc", a.spc, b.spc}, {"sgr", a.sgr, b.sgr}, {"dbr", a.dbr, b.dbr}, {"fpscr", a.fpscr, b.fpscr}, {"fpul", a.fpul, b.fpul}, {"cycles", a.cycles, b.cycles}};
        for (const auto& o : others) look(o.name, -1, o.a, o.b);

        const auto &x = translated.host.asked, &y = interpreted.host.asked;
        look("things asked of the host", -1, x.size(), y.size());
        for (size_t k = 0; k < x.size() && k < y.size(); ++k) {
            if (x[k] == y[k]) continue;
            look("what was asked", int(k), x[k].what, y[k].what);
            look("the address of what was asked", int(k), x[k].address, y[k].address);
            look("its kind", int(k), x[k].more, y[k].more);
            look("its value", int(k), x[k].value, y[k].value);
        }
        const auto &c = translated.host.checkpoints, &d = interpreted.host.checkpoints;
        if (time == Time::checkpoints) {
            look("the next checkpoint", -1, a.yield_at, b.yield_at);
            look("checkpoints", -1, c.size(), d.size());
            for (size_t k = 0; k < c.size() && k < d.size(); ++k) { look("the place of checkpoint ", int(k), c[k].first, d[k].first); look("the time of checkpoint ", int(k), c[k].second, d[k].second); }
        } else if (time == Time::owed) {
            look("a checkpoint is owed", -1, !c.empty() || a.yield_at == 0, !d.empty() || b.yield_at == 0);
        }
        if (std::memcmp(translated.memory.data(), interpreted.memory.data(), translated.memory.size()) != 0) {
            const auto at = std::mismatch(translated.memory.begin(), translated.memory.end(), interpreted.memory.begin());
            look("byte of main memory ", int(at.first - translated.memory.begin()), *at.first, *at.second);
            interpreted.memory = translated.memory;
        }
        return out;
    }
};

// Every register by chance. A processor without floating point has fpscr 0.
template <Profile P> inline Context any_processor(Chance& chance) {
    Context s;
    for (uint32_t& v : s.r) v = chance.number();
    for (uint32_t& v : s.bank) v = chance.number();
    for (uint32_t* v : {&s.gbr, &s.vbr, &s.mach, &s.macl, &s.ssr, &s.spc, &s.sgr, &s.dbr}) *v = chance.number();
    const uint32_t sr = chance.bits() & sr_bits(P);
    s.sr = sr & ~kSrSeparate;
    s.t = sr & 1;
    s.s = sr >> 1 & 1;
    s.q = sr >> 8 & 1;
    s.m = sr >> 9 & 1;
    if (P == Profile::sh4) {
        for (uint32_t& v : s.fr) v = chance.real();
        for (uint32_t& v : s.xf) v = chance.real();
        for (uint32_t& v : s.sq) v = chance.bits();
        s.fpscr = (chance.bits() & (kFpscrBits & ~kFpscrRound)) | chance.below(2);
        s.fpul = chance.number();
    }
    s.cycles = 1000;
    s.yield_at = kNever;
    return s;
}
// An address where nothing but devices is, also when a displacement or another register is added to it. Even, so that it can be the address of an instruction.
template <Profile P> inline uint32_t outside(Chance& chance) { return (chance.number() & 0x0FFFFFFEu) | (P == Profile::sh4 ? 0x10000000u : 0x40000000u); }

}  // namespace nue::legacy::sh::test
