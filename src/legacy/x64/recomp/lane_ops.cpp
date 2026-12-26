// The list of lane instructions (lane_ops.h): the SSE families add theirs when they register, the AVX family reads it when it emits.
#include "lane_ops.h"

#include <deque>
#include <unordered_map>

namespace nue::x64recomp {
namespace {
struct Lists { std::deque<LaneOp> all; std::unordered_map<int, const LaneOp*> by_vex, by_legacy; };         // key: the mnemonic twice, plus one for ShiftImm
int key(ZydisMnemonic m, bool by_immediate) { return int(m) * 2 + by_immediate; }
Lists& lists() { static auto* l = new Lists; return *l; }
const LaneOp* find(const std::unordered_map<int, const LaneOp*>& in, int k) { const auto it = in.find(k); return it == in.end() ? nullptr : it->second; }
}  // namespace

void add_lane_op(const LaneOp& op) {
    Lists& l = lists();
    l.all.push_back(op);
    const bool by_immediate = op.shape == LaneShape::ShiftImm;
    if (op.legacy != ZYDIS_MNEMONIC_INVALID) l.by_legacy[key(op.legacy, by_immediate)] = &l.all.back();
    if (op.vex != ZYDIS_MNEMONIC_INVALID) l.by_vex[key(op.vex, by_immediate)] = &l.all.back();
}
const LaneOp* lane_op_of_vex(ZydisMnemonic vex, bool by_immediate) { return find(lists().by_vex, key(vex, by_immediate)); }
const LaneOp* lane_op_of_legacy(ZydisMnemonic legacy, bool by_immediate) { return find(lists().by_legacy, key(legacy, by_immediate)); }

}  // namespace nue::x64recomp
