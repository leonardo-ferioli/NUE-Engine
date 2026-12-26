// The list of lane instructions (lane_ops.h): the SSE families add theirs when they register, the AVX family reads it when it emits.
#include "lane_ops.h"

#include <deque>
#include <unordered_map>

namespace nue::x64recomp {
namespace {
struct Lists { std::deque<LaneOp> all; std::unordered_map<int, const LaneOp*> by_vex, by_legacy; };
Lists& lists() { static auto* l = new Lists; return *l; }
const LaneOp* find(const std::unordered_map<int, const LaneOp*>& in, ZydisMnemonic m) { const auto it = in.find(m); return it == in.end() ? nullptr : it->second; }
}  // namespace

void add_lane_op(const LaneOp& op) {
    Lists& l = lists();
    l.all.push_back(op);
    if (op.legacy != ZYDIS_MNEMONIC_INVALID) l.by_legacy[op.legacy] = &l.all.back();
    if (op.vex != ZYDIS_MNEMONIC_INVALID) l.by_vex[op.vex] = &l.all.back();
}
const LaneOp* lane_op_of_vex(ZydisMnemonic vex) { return find(lists().by_vex, vex); }
const LaneOp* lane_op_of_legacy(ZydisMnemonic legacy) { return find(lists().by_legacy, legacy); }

}  // namespace nue::x64recomp
