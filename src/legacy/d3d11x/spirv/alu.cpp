// Arithmetic, comparisons, bit operations and conversions.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;

bool Translator::alu(const In& in) { return alu_float(in) || alu_int(in); }

bool Translator::alu_float(const In& in) {
    if (in.operands.empty()) return false;
    const Operand& d = in.operands[0];
    const uint32_t mask = d.mask, n = bits(mask);
    const auto src = [&](size_t i) { return load(in.operands.at(i), mask, Num::F); };
    const auto done = [&](Id v) { store(d, v, Num::F, in.saturate); return true; };
    const auto exact = [&](Id v) { if (in.token >> 19 & 15) m_.decorate(v, {DecNoContraction}); return v; };   // `precise` in the source
    const auto ext1 = [&](uint32_t fn) { return done(m_.ext(fn, vec(Num::F, n), {src(1)})); };
    const auto compare = [&](uint32_t op) {
        const Id c = m_.op_id(op, m_.t_vec(m_.t_bool(), n), {src(1), src(2)});
        store(d, m_.op_id(OpSelect, vec(Num::U, n), {c, same(m_.u32(0xffffffff), n, Num::U), same(m_.u32(0), n, Num::U)}), Num::U);
        return true;
    };
    const auto dot = [&](uint32_t m) { return done(splat(exact(m_.op_id(OpDot, m_.t_float(), {load(in.operands.at(1), m, Num::F), load(in.operands.at(2), m, Num::F)})), Num::F, n)); };
    if (in.op != Op::sincos && !n && d.type != OT::Null) return false;
    switch (in.op) {
        case Op::add: return done(exact(m_.op_id(OpFAdd, vec(Num::F, n), {src(1), src(2)})));
        case Op::mul: return done(exact(m_.op_id(OpFMul, vec(Num::F, n), {src(1), src(2)})));
        case Op::mad: return done(exact(m_.op_id(OpFAdd, vec(Num::F, n), {exact(m_.op_id(OpFMul, vec(Num::F, n), {src(1), src(2)})), src(3)})));
        case Op::div: return done(m_.op_id(OpFDiv, vec(Num::F, n), {src(1), src(2)}));
        case Op::rcp: return done(m_.op_id(OpFDiv, vec(Num::F, n), {same(m_.f32(1), n, Num::F), src(1)}));
        case Op::dp2: return dot(3);
        case Op::dp3: return dot(7);
        case Op::dp4: return dot(15);
        case Op::min: return done(m_.ext(GNMin, vec(Num::F, n), {src(1), src(2)}));
        case Op::max: return done(m_.ext(GNMax, vec(Num::F, n), {src(1), src(2)}));
        case Op::exp: return ext1(GExp2);
        case Op::log: return ext1(GLog2);
        case Op::sqrt: return ext1(GSqrt);
        case Op::rsq: return ext1(GInverseSqrt);
        case Op::round_ne: return ext1(GRoundEven);
        case Op::round_ni: return ext1(GFloor);
        case Op::round_pi: return ext1(GCeil);
        case Op::round_z: return ext1(GTrunc);
        case Op::frc: { const Id v = src(1); return done(m_.op_id(OpFSub, vec(Num::F, n), {v, m_.ext(GFloor, vec(Num::F, n), {v})})); }
        case Op::mov: {
            // Without a float modifier a mov is a copy of bits.
            const Operand& s = in.operands.at(1);
            if (!in.saturate && !s.negate && !s.absolute) { store(d, load(s, mask, Num::U), Num::U); return true; }
            return done(src(1));
        }
        case Op::sincos: {
            for (size_t i = 0; i < 2; ++i) {
                const Operand& t = in.operands[i];
                if (t.type != OT::Null) store(t, m_.ext(i ? GCos : GSin, vec(Num::F, bits(t.mask)), {load(in.operands.at(2), t.mask, Num::F)}), Num::F, in.saturate);
            }
            return true;
        }
        case Op::eq: return compare(OpFOrdEqual);
        case Op::ne: return compare(OpFUnordNotEqual);
        case Op::lt: return compare(OpFOrdLessThan);
        case Op::ge: return compare(OpFOrdGreaterThanEqual);
        case Op::deriv_rtx: return done(m_.op_id(OpDPdx, vec(Num::F, n), {src(1)}));
        case Op::deriv_rty: return done(m_.op_id(OpDPdy, vec(Num::F, n), {src(1)}));
        case Op::deriv_rtx_coarse: m_.capability(CapDerivativeControl); return done(m_.op_id(OpDPdxCoarse, vec(Num::F, n), {src(1)}));
        case Op::deriv_rty_coarse: m_.capability(CapDerivativeControl); return done(m_.op_id(OpDPdyCoarse, vec(Num::F, n), {src(1)}));
        case Op::deriv_rtx_fine: m_.capability(CapDerivativeControl); return done(m_.op_id(OpDPdxFine, vec(Num::F, n), {src(1)}));
        case Op::deriv_rty_fine: m_.capability(CapDerivativeControl); return done(m_.op_id(OpDPdyFine, vec(Num::F, n), {src(1)}));
        case Op::ftoi: store(d, m_.op_id(OpConvertFToS, vec(Num::I, n), {src(1)}), Num::I); return true;
        case Op::ftou:   // negative numbers and NaN give 0 in Direct3D, SPIR-V leaves them undefined
            store(d, m_.op_id(OpConvertFToU, vec(Num::U, n), {m_.ext(GNMax, vec(Num::F, n), {src(1), same(m_.f32(0), n, Num::F)})}), Num::U); return true;
        case Op::itof: return done(m_.op_id(OpConvertSToF, vec(Num::F, n), {load(in.operands.at(1), mask, Num::I)}));
        case Op::utof: return done(m_.op_id(OpConvertUToF, vec(Num::F, n), {load(in.operands.at(1), mask, Num::U)}));
        default: return false;
    }
}

bool Translator::alu_int(const In& in) {
    if (in.operands.empty()) return false;
    const Operand& d = in.operands[0];
    const uint32_t mask = d.mask, n = bits(mask);
    const auto u = [&](size_t i) { return load(in.operands.at(i), mask, Num::U); };
    const auto s = [&](size_t i) { return load(in.operands.at(i), mask, Num::I); };
    const auto done = [&](Id v) { store(d, v, Num::U); return true; };
    const auto uop = [&](uint32_t op, const Words& a) { return m_.op_id(op, vec(Num::U, n), a); };
    const auto all = [&](uint32_t v) { return same(m_.u32(v), n, Num::U); };
    const auto compare = [&](uint32_t op, bool is_signed) {
        const Id c = is_signed ? m_.op_id(op, m_.t_vec(m_.t_bool(), n), {s(1), s(2)}) : m_.op_id(op, m_.t_vec(m_.t_bool(), n), {u(1), u(2)});
        return done(uop(OpSelect, {c, all(0xffffffff), all(0)}));
    };
    const auto shift = [&](uint32_t op) {
        const Id amount = uop(OpBitwiseAnd, {u(2), all(31)});
        if (op != OpShiftRightArithmetic) return done(uop(op, {u(1), amount}));
        store(d, m_.op_id(op, vec(Num::I, n), {s(1), amount}), Num::I);
        return true;
    };
    // An instruction whose SPIR-V form takes one scalar count: component by component.
    const auto each = [&](size_t first, auto&& f) {
        Words r;
        for (uint32_t c = 0; c < 4; ++c) {
            if (!(mask >> c & 1)) continue;
            Words a; for (size_t i = first; i < in.operands.size(); ++i) a.push_back(load(in.operands[i], 1u << c, Num::U));
            r.push_back(f(a));
        }
        return done(n == 1 ? r[0] : m_.construct(vec(Num::U, n), r));
    };
    const Id t_u = m_.t_uint();
    const auto low5 = [&](Id v) { return m_.op_id(OpBitwiseAnd, t_u, {v, m_.u32(31)}); };
    // Two destinations with their own masks (imul, udiv ...).
    const auto wide = [&](uint32_t op, bool is_signed) {
        const Num k = is_signed ? Num::I : Num::U;
        const Operand &hi = in.operands[0], &lo = in.operands.at(1);
        if (hi.type != OT::Null) {
            const uint32_t c = bits(hi.mask);
            const Id t = m_.type(OpTypeStruct, {vec(k, c), vec(k, c)});
            const Id r = m_.op_id(op, t, {load(in.operands.at(2), hi.mask, k), load(in.operands.at(3), hi.mask, k)});
            const Id high = m_.op_id(OpCompositeExtract, vec(k, c), {r, 1}), low = m_.op_id(OpCompositeExtract, vec(k, c), {r, 0});
            if (lo.type != OT::Null) { if (lo.mask != hi.mask) fail("wide multiplication with two masks"); }
            store(hi, high, k); store(lo, low, k);
        } else if (lo.type != OT::Null) store(lo, m_.op_id(OpIMul, vec(k, bits(lo.mask)), {load(in.operands.at(2), lo.mask, k), load(in.operands.at(3), lo.mask, k)}), k);
        return true;
    };
    switch (in.op) {
        case Op::imul: return wide(OpSMulExtended, true);
        case Op::umul: return wide(OpUMulExtended, false);
        case Op::udiv: {
            Id values[2] = {};
            for (size_t i = 0; i < 2; ++i) {
                const Operand& t = in.operands[i];
                if (t.type == OT::Null) continue;
                const uint32_t c = bits(t.mask);
                const Id a = load(in.operands.at(2), t.mask, Num::U), b = load(in.operands.at(3), t.mask, Num::U), max = same(m_.u32(0xffffffff), c, Num::U);
                const Id zero = m_.op_id(OpIEqual, m_.t_vec(m_.t_bool(), c), {b, same(m_.u32(0), c, Num::U)});
                const Id safe = m_.op_id(OpSelect, vec(Num::U, c), {zero, same(m_.u32(1), c, Num::U), b});
                values[i] = m_.op_id(OpSelect, vec(Num::U, c), {zero, max, m_.op_id(i ? OpUMod : OpUDiv, vec(Num::U, c), {a, safe})});
            }
            for (size_t i = 0; i < 2; ++i) if (values[i]) store(in.operands[i], values[i], Num::U);
            return true;
        }
        case Op::uaddc: case Op::usubb: {
            const Id t = m_.type(OpTypeStruct, {vec(Num::U, n), vec(Num::U, n)});
            const Id r = m_.op_id(in.op == Op::uaddc ? OpIAddCarry : OpISubBorrow, t, {u(2), u(3)});
            const Id a = m_.op_id(OpCompositeExtract, vec(Num::U, n), {r, 0}), b = m_.op_id(OpCompositeExtract, vec(Num::U, n), {r, 1});
            store(d, a, Num::U); store(in.operands[1], b, Num::U);
            return true;
        }
        case Op::swapc: {
            const Id c = m_.op_id(OpINotEqual, m_.t_vec(m_.t_bool(), n), {u(2), all(0)}), a = u(3), b = u(4);
            const Id x = uop(OpSelect, {c, b, a}), y = uop(OpSelect, {c, a, b});
            store(d, x, Num::U); store(in.operands[1], y, Num::U);
            return true;
        }
        default: break;
    }
    if (!n) return false;
    switch (in.op) {
        case Op::and_: return done(uop(OpBitwiseAnd, {u(1), u(2)}));
        case Op::or_: return done(uop(OpBitwiseOr, {u(1), u(2)}));
        case Op::xor_: return done(uop(OpBitwiseXor, {u(1), u(2)}));
        case Op::not_: return done(uop(OpNot, {u(1)}));
        case Op::iadd: return done(uop(OpIAdd, {u(1), u(2)}));
        case Op::ineg: return done(uop(OpSNegate, {u(1)}));
        case Op::imad: case Op::umad: return done(uop(OpIAdd, {uop(OpIMul, {u(1), u(2)}), u(3)}));
        case Op::imin: store(d, m_.ext(GSMin, vec(Num::I, n), {s(1), s(2)}), Num::I); return true;
        case Op::imax: store(d, m_.ext(GSMax, vec(Num::I, n), {s(1), s(2)}), Num::I); return true;
        case Op::umin: return done(m_.ext(GUMin, vec(Num::U, n), {u(1), u(2)}));
        case Op::umax: return done(m_.ext(GUMax, vec(Num::U, n), {u(1), u(2)}));
        case Op::ieq: return compare(OpIEqual, false);
        case Op::ine: return compare(OpINotEqual, false);
        case Op::ilt: return compare(OpSLessThan, true);
        case Op::ige: return compare(OpSGreaterThanEqual, true);
        case Op::ult: return compare(OpULessThan, false);
        case Op::uge: return compare(OpUGreaterThanEqual, false);
        case Op::ishl: return shift(OpShiftLeftLogical);
        case Op::ushr: return shift(OpShiftRightLogical);
        case Op::ishr: return shift(OpShiftRightArithmetic);
        case Op::movc: {
            const Id c = m_.op_id(OpINotEqual, m_.t_vec(m_.t_bool(), n), {u(1), all(0)});
            const Operand &a = in.operands.at(2), &b = in.operands.at(3);
            if (!in.saturate && !a.negate && !a.absolute && !b.negate && !b.absolute) return done(uop(OpSelect, {c, u(2), u(3)}));
            store(d, m_.op_id(OpSelect, vec(Num::F, n), {c, load(a, mask, Num::F), load(b, mask, Num::F)}), Num::F, in.saturate);
            return true;
        }
        case Op::countbits: return done(uop(OpBitCount, {u(1)}));
        case Op::bfrev: return done(uop(OpBitReverse, {u(1)}));
        case Op::firstbit_lo: return done(m_.ext(GFindILsb, vec(Num::U, n), {u(1)}));
        case Op::firstbit_hi: case Op::firstbit_shi: {   // counted from the top bit; -1 stays -1
            const Id v = in.op == Op::firstbit_hi ? m_.ext(GFindUMsb, vec(Num::U, n), {u(1)}) : cast(m_.ext(GFindSMsb, vec(Num::I, n), {s(1)}), Num::I, Num::U, n);
            const Id none = m_.op_id(OpIEqual, m_.t_vec(m_.t_bool(), n), {v, all(0xffffffff)});
            return done(uop(OpSelect, {none, v, uop(OpISub, {all(31), v})}));
        }
        // Widths and offsets use their low five bits; a field that would pass bit 31 is cut there.
        case Op::ubfe: case Op::ibfe: return each(1, [&](const Words& a) {
            const Id width = low5(a[0]), offset = low5(a[1]);
            const Id fit = m_.ext(GUMin, t_u, {width, m_.op_id(OpISub, t_u, {m_.u32(32), offset})});
            if (in.op == Op::ubfe) return m_.op_id(OpBitFieldUExtract, t_u, {a[2], offset, fit});
            return cast(m_.op_id(OpBitFieldSExtract, m_.t_int(), {cast(a[2], Num::U, Num::I, 1), offset, fit}), Num::I, Num::U, 1);
        });
        case Op::bfi: return each(1, [&](const Words& a) {
            const Id width = low5(a[0]), offset = low5(a[1]);
            const Id fit = m_.ext(GUMin, t_u, {width, m_.op_id(OpISub, t_u, {m_.u32(32), offset})});
            return m_.op_id(OpBitFieldInsert, t_u, {a[3], a[2], offset, fit});
        });
        case Op::f16tof32: return each(1, [&](const Words& a) {
            return cast(m_.op_id(OpCompositeExtract, m_.t_float(), {m_.ext(GUnpackHalf2x16, vec(Num::F, 2), {a[0]}), 0}), Num::F, Num::U, 1);
        });
        case Op::f32tof16: {
            Words r;
            for (uint32_t c = 0; c < 4; ++c)
                if (mask >> c & 1) r.push_back(m_.ext(GPackHalf2x16, t_u, {m_.op_id(OpCompositeConstruct, vec(Num::F, 2), {load(in.operands.at(1), 1u << c, Num::F), m_.f32(0)})}));
            return done(n == 1 ? r[0] : m_.construct(vec(Num::U, n), r));
        }
        default: return false;
    }
}

}  // namespace nue::d3d11x
