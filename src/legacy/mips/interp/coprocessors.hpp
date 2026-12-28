// What coprocessors 1 and 2 load and store, for every memory: the rest of them is compiled once (frame.hpp). And the PlayStation's geometry engine, whose functions the console brings.
#pragma once

#include "access.hpp"
#include "nue_legacy/mips/ops/fpu.hpp"
#include "nue_legacy/mips/ops/vfpu_memory.hpp"
#include "nue_legacy/mips/ops/vu0.hpp"

namespace nue::legacy::mips::interp {

// ---------------------------------------------------------------------------------------------------- PlayStation: emit/gte.cpp
template <class Memory> inline bool coprocessors(Frame<R3000Context>& f) {
    if (f.options.profile != Profile::r3000a) return false;
    const Word w = f.word;
    R3000Context& ctx = f.ctx;
    const GeometryEngine* const engine = f.options.geometry;
    const auto read_data = [&](unsigned reg) { return engine ? engine->read_data(ctx.cop2_data, reg) : ctx.cop2_data[reg]; };
    const auto write_data = [&](unsigned reg, uint32_t v) { if (engine) engine->write_data(ctx.cop2_data, reg, v); else ctx.cop2_data[reg] = v; };
    if (w.op() == 0x32) { write_data(w.rt(), read<Memory, uint32_t>(f, f.address())); return true; }                                                 // lwc2
    if (w.op() == 0x3A) { write<Memory, uint32_t>(f, f.address(), read_data(w.rt())); return true; }                                               // swc2
    if (w.op() != 0x12) return false;
    switch (w.rs()) {
    case 0x00: f.loaded32(w.rt(), read_data(w.rd())); return true;                                                                                 // mfc2
    case 0x02: f.loaded32(w.rt(), engine ? engine->read_control(ctx.cop2_control, w.rd()) : ctx.cop2_control[w.rd()]); return true;                 // cfc2
    case 0x04: write_data(w.rd(), uint32_t(f.b)); return true;                                                                                     // mtc2
    case 0x06:                                                                                                                                     // ctc2
        if (engine) engine->write_control(ctx.cop2_control, w.rd(), uint32_t(f.b));
        else ctx.cop2_control[w.rd()] = uint32_t(f.b);
        return true;
    default: break;
    }
    if (w.rs() < 16) return false;
    const uint32_t command = w.bits & 0x1FFFFFFu;
    if (engine) engine->command(ctx.cop2_data, ctx.cop2_control, command);
    else ctx.host->cop2(ctx, f.base, f.pc, Host<R3000Context>::Cop2::command, 0, command);
    return true;
}

// ---------------------------------------------------------------------------------------------------- Nintendo 64: emit/fpu_vr4300.cpp
// Status bit FR says what an odd register is: ops/fpu.hpp, above paired().
inline Fpr64& paired(Vr4300Context& ctx, unsigned n) { return ctx.f[n & 1 ? ops::fpu::paired(ctx, n) : n]; }
inline uint32_t word_of(const Vr4300Context& ctx, unsigned n) { return n & 1 ? ops::fpu::word(ctx, n) : ctx.f[n].u32; }
inline void set_word_of(Vr4300Context& ctx, unsigned n, uint32_t v) {
    if (n & 1) ops::fpu::set_word(ctx, n, v);
    else ctx.f[n].u32 = v;                                                                    // the upper half stays
}

template <class Memory> inline bool coprocessors(Frame<Vr4300Context>& f) {
    const unsigned ft = f.word.ft();
    switch (f.word.op()) {
    case 0x31: set_word_of(f.ctx, ft, read<Memory, uint32_t>(f, f.address())); return true;
    case 0x35: paired(f.ctx, ft).u64 = read<Memory, uint64_t>(f, f.address()); return true;
    case 0x39: write<Memory, uint32_t>(f, f.address(), word_of(f.ctx, ft)); return true;
    case 0x3D: write<Memory, uint64_t>(f, f.address(), paired(f.ctx, ft).u64); return true;
    default: return false;
    }
}

// ---------------------------------------------------------------------------------------------------- PlayStation 2: emit/fpu_r5900.cpp, r5900.cpp, vu0.cpp
template <class Memory> inline bool coprocessors(Frame<R5900Context>& f) {
    const Word w = f.word;
    R5900Context& ctx = f.ctx;
    const unsigned rt = w.rt(), rd = w.rd();
    switch (w.op()) {
    case 0x1E: {                                                                              // lq. The low four bits of the address are ignored (memory.hpp); a load to $0 is made: it may read a device
        const Reg128 v = load128<Memory>(ctx, f.base, f.address());
        if (rt) ctx.r[rt] = v;
        return true;
    }
    case 0x1F: store128<Memory>(ctx, f.base, f.address(), ctx.r[rt]); return true;             // sq
    case 0x31: ctx.f[w.ft()].u32 = read<Memory, uint32_t>(f, f.address()); return true;
    case 0x39: write<Memory, uint32_t>(f, f.address(), ctx.f[w.ft()].u32); return true;
    case 0x36: {                                                                              // lqc2
        const Reg128 v = load128<Memory>(ctx, f.base, f.address());
        if (rt) ctx.vf[rt] = ops::vu0::to_vector(v);
        return true;
    }
    case 0x3E: store128<Memory>(ctx, f.base, f.address(), ops::vu0::to_general(ctx.vf[rt])); return true;      // sqc2
    case 0x12: break;
    default: return false;
    }
    // vlqi and the others with vector unit 0's data memory: the second table of macro mode, functions 0x3C to 0x3F
    if (w.rs() < 16 || w.function() < 0x3C) return false;
    const unsigned index = w.sa() << 2 | (w.bits & 3), dest = w.bits >> 21 & 15;
    if (index < 0x34 || index > 0x3F || (index > 0x37 && index < 0x3E)) return false;
    if (index >= 0x3E && (dest == 0 || (dest & (dest - 1)))) return false;                     // vilwr and viswr name one lane
    with<16>(dest, [&](auto d) {
        constexpr unsigned lanes = decltype(d)::value;
        switch (index) {
        case 0x34: ops::vu0::lqi<Memory, lanes>(ctx, f.base, f.pc, rt, rd & 15); break;
        case 0x35: ops::vu0::sqi<Memory, lanes>(ctx, f.base, f.pc, rd, rt & 15); break;
        case 0x36: ops::vu0::lqd<Memory, lanes>(ctx, f.base, f.pc, rt, rd & 15); break;
        case 0x37: ops::vu0::sqd<Memory, lanes>(ctx, f.base, f.pc, rd, rt & 15); break;
        case 0x3E: ops::vu0::ilwr<Memory, lanes>(ctx, f.base, f.pc, rt & 15, rd & 15); break;
        default: ops::vu0::iswr<Memory, lanes>(ctx, f.base, f.pc, rt & 15, rd & 15); break;
        }
    });
    return true;
}

// ---------------------------------------------------------------------------------------------------- PSP: emit/fpu_allegrex.cpp, vfpu_memory.cpp
template <class Memory> inline bool coprocessors(Frame<AllegrexContext>& f) {
    namespace unit = ops::vfpu;
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    // The vector unit's register lies in two places and the offset counts in words: bits 0 and 1 of a single, bit 0 of a quad belong to the register. Bit 1 of a quad's makes lvr.q of lvl.q, and svr.q of svl.q
    const uint32_t at = uint32_t(f.a) + uint32_t(int32_t(int16_t(uint16_t(w.bits & 0xFFFC))));
    const unsigned single = unit::elements(w.rt() | (w.bits & 3) << 5, 1).e[0], quad = w.rt() | (w.bits & 1) << 5;
    const bool right = (w.bits & 2) != 0;
    const auto put = [&](uint32_t to, uint32_t v) { write<Memory, uint32_t>(f, to, v); };
    switch (w.op()) {
    case 0x31: ctx.f[w.ft()].u32 = read<Memory, uint32_t>(f, f.address()); return true;
    case 0x39: write<Memory, uint32_t>(f, f.address(), ctx.f[w.ft()].u32); return true;
    case 0x32: ctx.v[single] = unit::number(read<Memory, uint32_t>(f, at)); return true;       // lv.s
    case 0x3A: write<Memory, uint32_t>(f, at, unit::bits(ctx.v[single])); return true;         // sv.s
    case 0x36: unit::put_register(ctx, unit::loaded(load128<Memory>(ctx, f.base, at)), quad, 4); return true;                       // lv.q
    case 0x3E: store128<Memory>(ctx, f.base, at, unit::quad_of(unit::get_register(ctx, quad, 4))); return true;                     // sv.q
    case 0x35: {
        const Reg128 v = load128<Memory>(ctx, f.base, at);
        unit::put_register(ctx, right ? unit::lvr(v, at) : unit::lvl(v, at), quad, 4);
        return true;
    }
    case 0x3D:
        if (right) unit::svr(unit::get_register(ctx, quad, 4), at, put);
        else unit::svl(unit::get_register(ctx, quad, 4), at, put);
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
