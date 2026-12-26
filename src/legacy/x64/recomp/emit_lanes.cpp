// The legacy (SSE) form of every lane instruction, written from its description (lane_ops.h).
#include "families.h"
#include "lane_ops.h"

namespace nue::x64recomp {
namespace {

// The MMX form of an instruction has the same mnemonic; it is the MMX family's.
bool is_mmx(const Emit& e, unsigned i) { return e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == ZYDIS_REGCLASS_MMX; }

}  // namespace

bool emit_lane_op(Emit& e) {
    const unsigned operands = e.count();
    if (operands < 2 || !e.is_register(0) || is_mmx(e, 0) || is_mmx(e, 1)) return false;
    const bool immediate = e.is_immediate(operands - 1);
    const LaneOp* op = lane_op_of_legacy(e.in.info.mnemonic, immediate && operands == 2);
    if (!op) return false;
    const bool wants_immediate = op->shape == LaneShape::BinaryImm || op->shape == LaneShape::UnaryImm || op->shape == LaneShape::ShiftImm;
    const bool has_source = op->shape != LaneShape::ShiftImm;
    if (immediate != wants_immediate || operands != 1u + has_source + wants_immediate) return false;

    std::string call = op->helper;
    if (wants_immediate) call += e.format("<0x%x>", unsigned(e.operand(operands - 1).imm.value.u & 0xFF));
    call += op->context ? "(c, " : "(";
    e.line("{");
    call += e.vector(0, 16);
    if (has_source) call += ", " + e.vector(1, op->memory_bytes);
    e.line("%s);", call.c_str());
    e.line("}");
    return true;
}

void register_lane_ops(Registry& r, std::initializer_list<LaneOp> ops) {
    for (const LaneOp& op : ops) {
        add_lane_op(op);
        r.add(op.legacy, &emit_lane_op);
    }
}

}  // namespace nue::x64recomp
