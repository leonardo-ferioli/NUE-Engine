// Coprocessor 2 of the PlayStation 2: vector unit 0 in macro mode. Here: moves, the control registers, the integer registers, its programs. The operations on lanes: vu0_vector.cpp; loads and stores: coprocessors.hpp;
// the branches: flow.hpp. What each control register is, by number, and why the ones that are written here with a plain number read as that: emit/vu0.cpp, which is the recompiler's side.
#include "frame.hpp"
#include "nue_legacy/mips/ops/vu0.hpp"

namespace nue::legacy::mips::interp {

namespace {

using Cop2 = Host<R5900Context>::Cop2;

uint32_t read_control(Frame<R5900Context>& f, unsigned n) {                                       // cfc2
    const R5900Context& ctx = f.ctx;
    switch (n) {
    case 0: case 23: case 25: return 0;
    case 16: return ctx.vu_status;
    case 17: return ctx.vu_mac;
    case 18: return ctx.vu_clip;
    case 19: return 0x2E30;
    case 20: return ctx.vu_r & 0x7FFFFF;
    case 21: return ctx.vu_i.u32;
    case 22: return ctx.vu_q.u32;
    case 24: return 0xC0C;
    case 26: return ctx.vu_tpc;
    case 27: return ctx.vu_cmsar0;
    default: return n < 16 ? ctx.vi[n] : uint32_t(f.ctx.host->cop2(f.ctx, f.base, f.pc, Cop2::read_control, n, 0));
    }
}
void write_control(Frame<R5900Context>& f, unsigned n, uint32_t v) {                              // ctc2
    R5900Context& ctx = f.ctx;
    switch (n) {
    case 0: case 17: case 19: case 23: case 24: case 25: case 26: case 29: case 30: return;       // a constant, read only, or reserved
    case 16: ctx.vu_status = (ctx.vu_status & 0x3F) | (v & 0xFC0); return;
    case 18: ctx.vu_clip = v & 0xFFFFFF; return;
    case 20: ctx.vu_r = ops::ee_float::random_from(v); return;
    case 21: ctx.vu_i.u32 = v; return;
    case 22: ctx.vu_q.u32 = v; return;
    case 27: ctx.vu_cmsar0 = v & 0xFFFF; return;
    case 28: case 31: ctx.host->cop2(ctx, f.base, f.pc, Cop2::write_control, n, v); return;
    default: ctx.vi[n] = uint16_t(v); return;
    }
}

bool move(Frame<R5900Context>& f) {
    const Word w = f.word;
    R5900Context& ctx = f.ctx;
    const unsigned rt = w.rt(), rs = w.rs(), other = w.fs();
    if (rs != 0x01 && rs != 0x02 && rs != 0x05 && rs != 0x06) return false;
    if (w.bits & 1) ctx.host->cop2(ctx, f.base, f.pc, Cop2::wait, 0, 0);                           // the forms with .i wait for the unit's program
    switch (rs) {
    case 0x01: if (rt) ctx.r[rt] = ops::vu0::to_general(ctx.vf[other]); break;                    // qmfc2
    case 0x02: f.write32(rt, read_control(f, other)); break;
    case 0x05: if (other) ctx.vf[other] = ops::vu0::to_vector(ctx.r[rt]); break;                  // qmtc2
    default: write_control(f, other, uint32_t(f.b)); break;
    }
    return true;
}

// The first table's operations on integer registers, of which there are sixteen: the fields are one bit longer. Register 0 stays 0.
bool integers(Frame<R5900Context>& f) {
    const Word w = f.word;
    uint16_t* const vi = f.ctx.vi;
    const unsigned d = w.fd() & 15, t = w.ft() & 15;
    const uint32_t x = vi[w.fs() & 15], y = vi[t];
    switch (w.function()) {
    case 0x30: if (d) vi[d] = uint16_t(x + y); return true;                                       // viadd, visub, viaddi, viand, vior
    case 0x31: if (d) vi[d] = uint16_t(x - y); return true;
    case 0x32: if (t) vi[t] = uint16_t(x + uint32_t(int(w.sa() ^ 16) - 16)); return true;          // five bits with a sign
    case 0x34: if (d) vi[d] = uint16_t(x & y); return true;
    case 0x35: if (d) vi[d] = uint16_t(x | y); return true;
    default: return false;
    }
}

bool start(Frame<R5900Context>& f) {
    uint32_t program;
    if (f.word.function() == 0x38) program = (f.word.bits >> 6 & 0x7FFF) * 8;                     // vcallms
    else if (f.word.function() == 0x39) program = f.ctx.vu_cmsar0 * 8;                            // vcallmsr
    else return false;
    f.ctx.host->cop2(f.ctx, f.base, f.pc, Cop2::start_program, 0, program);
    return true;
}

}  // namespace

bool vector0(Frame<R5900Context>& f) {
    if (f.word.op() != 0x12) return false;
    if (f.word.rs() < 16) return move(f);
    return integers(f) || start(f) || vector0_lanes(f);
}

}  // namespace nue::legacy::mips::interp
