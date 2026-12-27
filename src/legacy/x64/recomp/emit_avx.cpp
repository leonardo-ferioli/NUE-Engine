// nue_x64_recomp, family "avx": the VEX form of every lane instruction (lane_ops.h), and what only AVX has: broadcasts, whole halves (vinsertf128,
// vextractf128, vperm2f128), vpermilps and vpermilpd, vmaskmovps and vmaskmovpd, blends by a register, vzeroupper and vzeroall. The other VEX forms, those of
// the moves, the conversions between widths, the flags and the single elements, are in emit_avx_moves.cpp. Helpers: include/nue_legacy/x64/x64_avx.h. What is
// covered and where it differs from the processor: notes/avx.md.
//
// The lane instructions of the SSE families are found by their VEX mnemonic, so an SSE family that gains one gains its VEX form too, if it registers before
// this one (families.cpp). AVX2, FMA and BMI2 are not on the console: their forms answer false, and the tool reports them.
#include "avx.h"

namespace nue::x64recomp {

void write_vex(Emit& e, Sources sources, const std::string& low, const std::string& high, unsigned memory_bytes) {
    const bool whole = is_ymm(e, 0), two = sources == Sources::Two;
    const unsigned source = two ? 2 : 1;
    const bool braces = e.is_memory(source);           // for the temporary it is loaded into
    if (braces) e.line("{");
    const std::string from = e.vector(source, whole ? 32 : memory_bytes);
    const std::string functions = whole ? low + ", " + high : low;
    const std::string first = two ? e.format("c.v[%u], ", e.vector_index(1)) : std::string();
    e.line("x64_vex%s%s<%s>(c.v[%u], %s%s);", whole ? "256" : "128", two ? "" : "_unary", functions.c_str(), e.vector_index(0), first.c_str(), from.c_str());
    if (braces) e.line("}");
}

namespace {

bool emit_lane_op_vex(Emit& e) {
    const unsigned operands = e.count();
    if (operands < 2 || !e.is_register(0)) return false;                     // to memory: emit_avx_moves.cpp
    const bool immediate = e.is_immediate(operands - 1);
    const LaneOp* op = immediate ? lane_op_of_vex(e.in.info.mnemonic, true) : nullptr;
    if (!op) op = lane_op_of_vex(e.in.info.mnemonic);
    if (!op || op->context) return false;                                    // none of those that take the context has a VEX form
    const LaneShape shape = op->shape;
    const bool wants_immediate = shape == LaneShape::BinaryImm || shape == LaneShape::UnaryImm || shape == LaneShape::ShiftImm;
    const bool two = shape == LaneShape::Binary || shape == LaneShape::BinaryImm || shape == LaneShape::ScalarBinary || shape == LaneShape::ScalarUnary;
    if (immediate != wants_immediate || operands != 2u + two + wants_immediate) return false;

    const unsigned value = immediate ? immediate_of(e) : 0;
    const auto function = [&](unsigned v) { return immediate ? e.format("%s<0x%x>", op->helper, v) : std::string(op->helper); };
    if (shape == LaneShape::ShiftImm) {                                      // of 128 bits only: integers of 256 are AVX2
        if (!is_xmm(e, 0)) return false;
        e.line("x64_vex128_shift<%s>(c.v[%u], c.v[%u]);", function(value).c_str(), e.vector_index(0), e.vector_index(1));
        return true;
    }
    write_vex(e, two ? Sources::Two : Sources::One, function(value), function(value >> op->upper_shift), op->memory_bytes);
    return true;
}

// ---- whole halves

bool emit_broadcast(Emit& e) {                         // from memory only: from a register it is AVX2
    const char* function = e.in.is(ZYDIS_MNEMONIC_VBROADCASTSS) ? "x64_pshufd<0>" : e.in.is(ZYDIS_MNEMONIC_VBROADCASTSD) ? "x64_movddup" : "x64_movaps";
    e.line("{");
    const std::string source = e.vector(1, e.bits(1) / 8);
    e.line("%s<%s>(c.v[%u], %s); }", is_ymm(e, 0) ? "x64_vbroadcast" : "x64_vex128_unary", function, e.vector_index(0), source.c_str());
    return true;
}

bool emit_insertf128(Emit& e) {
    e.line("{");
    const std::string source = e.vector(2, 16);
    e.line("x64_vinsertf128<%u>(c.v[%u], c.v[%u], %s); }", immediate_of(e) & 1, e.vector_index(0), e.vector_index(1), source.c_str());
    return true;
}

bool emit_extractf128(Emit& e) {
    const std::string half = e.format("x64_half<%u>(c.v[%u])", immediate_of(e) & 1, e.vector_index(1));
    if (e.is_memory(0)) e.line("x64_vstore(%s, %s, 16);", e.address(0).c_str(), half.c_str());
    else e.line("c.v[%u] = %s;", e.vector_index(0), half.c_str());           // its upper half is zero
    return true;
}

bool emit_perm2f128(Emit& e) {
    e.line("{");
    const std::string source = e.vector(2, 32);
    e.line("x64_vperm2f128<0x%x>(c.v[%u], c.v[%u], %s); }", immediate_of(e), e.vector_index(0), e.vector_index(1), source.c_str());
    return true;
}

bool emit_zero(Emit& e) {
    e.line("%s(c);", e.in.is(ZYDIS_MNEMONIC_VZEROALL) ? "x64_vzeroall" : "x64_vzeroupper");
    return true;
}

// ---- elements chosen by a register or an immediate

bool emit_permil(Emit& e) {
    const bool floats = e.in.is(ZYDIS_MNEMONIC_VPERMILPS);
    if (!e.is_immediate(2)) {
        const char* function = floats ? "x64_permilps" : "x64_permilpd";
        write_vex(e, Sources::Two, function, function);
        return true;
    }
    // Floats: four choices of two bits, the same for both halves. Doubles: a bit for each of the four.
    const unsigned i = immediate_of(e);
    if (floats) write_vex(e, Sources::One, e.format("x64_pshufd<0x%x>", i), e.format("x64_pshufd<0x%x>", i));
    else write_vex(e, Sources::One, e.format("x64_permilpd_imm<0x%x>", i & 3), e.format("x64_permilpd_imm<0x%x>", i >> 2 & 3));
    return true;
}

bool emit_blendv(Emit& e) {                            // the mask is a register of its own, operand 3
    const char* function = e.in.is(ZYDIS_MNEMONIC_VBLENDVPS) ? "x64_blendvps" : e.in.is(ZYDIS_MNEMONIC_VBLENDVPD) ? "x64_blendvpd" : "x64_pblendvb";
    const bool whole = is_ymm(e, 0);
    e.line("{");
    const std::string source = e.vector(2, whole ? 32 : 16);
    e.line("x64_vblendv%s<%s>(c.v[%u], c.v[%u], %s, c.v[%u]); }", whole ? "256" : "128", function, e.vector_index(0), e.vector_index(1), source.c_str(),
           e.vector_index(3));
    return true;
}

bool emit_maskmov(Emit& e) {                           // operand 1 is the mask, both ways
    const bool store = e.is_memory(0), floats = e.in.is(ZYDIS_MNEMONIC_VMASKMOVPS);
    const unsigned elements = (is_ymm(e, 1) ? 32 : 16) / (floats ? 4 : 8);
    const std::string kind = e.format("<%s, %u>", floats ? "uint32_t" : "uint64_t", elements);
    if (store) e.line("x64_vmaskmov_store%s(%s, c.v[%u], c.v[%u]);", kind.c_str(), e.address(0).c_str(), e.vector_index(1), e.vector_index(2));
    else e.line("x64_vmaskmov_load%s(c.v[%u], c.v[%u], %s);", kind.c_str(), e.vector_index(0), e.vector_index(1), e.address(2).c_str());
    return true;
}

}  // namespace

void register_avx(Registry& r) {
    for (int i = 1; i <= ZYDIS_MNEMONIC_MAX_VALUE; ++i) {
        const auto m = static_cast<ZydisMnemonic>(i);
        if (lane_op_of_vex(m) || lane_op_of_vex(m, true)) r.add(m, &console_avx<emit_lane_op_vex>);
    }
    register_avx_moves(r);

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VBROADCASTSS, ZYDIS_MNEMONIC_VBROADCASTSD, ZYDIS_MNEMONIC_VBROADCASTF128})
        r.add(m, &console_avx<emit_broadcast>);
    r.add(ZYDIS_MNEMONIC_VINSERTF128, &console_avx<emit_insertf128>);
    r.add(ZYDIS_MNEMONIC_VEXTRACTF128, &console_avx<emit_extractf128>);
    r.add(ZYDIS_MNEMONIC_VPERM2F128, &console_avx<emit_perm2f128>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VZEROUPPER, ZYDIS_MNEMONIC_VZEROALL}) r.add(m, &console_avx<emit_zero>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VPERMILPS, ZYDIS_MNEMONIC_VPERMILPD}) r.add(m, &console_avx<emit_permil>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VBLENDVPS, ZYDIS_MNEMONIC_VBLENDVPD, ZYDIS_MNEMONIC_VPBLENDVB}) r.add(m, &console_avx<emit_blendv>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMASKMOVPS, ZYDIS_MNEMONIC_VMASKMOVPD}) r.add(m, &console_avx<emit_maskmov>);
}

}  // namespace nue::x64recomp
