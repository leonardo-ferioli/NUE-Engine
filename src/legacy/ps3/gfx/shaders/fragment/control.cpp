// Choices, loops, subroutines. The offsets in the instructions are taken as they are and have to nest, as compilers write them; the hardware's stacks could do more.
#include "shaders/fragment/translator.hpp"

#include <algorithm>

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

namespace {
std::string where(const Instruction& in) {
    const char* what = name(in.op);
    return (what ? std::string(what) : "operation " + std::to_string(uint32_t(in.op))) + " in slot " + std::to_string(in.slot);
}
}  // namespace

const Instruction& Translator::at(uint32_t slot) const {
    const auto it = by_slot_.find(slot);
    if (it == by_slot_.end()) fail("slot " + std::to_string(slot) + " is no instruction of the program");
    return program_[it->second];
}

Id Translator::taken(const Instruction& in) { return is_conditional(in) ? w_.pure(OpAny, w_.t_bool(), {condition(in)}) : 0; }

void Translator::check_calls(uint32_t slot, std::set<uint32_t>& open) {
    if (!open.insert(slot).second) fail("the subroutine in slot " + std::to_string(slot) + " calls itself");
    // What belongs to a routine: from its first slot up to the return or the end that no choice goes round.
    uint32_t needed = 0;
    for (size_t i = by_slot_.at(slot); i < program_.size(); ++i) {
        const Instruction& in = program_[i];
        if (slot != 0 && in.end && in.op != Op::RET) ends_in_routine_ = true;
        if (in.op == Op::CAL && in.condition) { at(in.else_slot); check_calls(in.else_slot, open); }
        if (in.op == Op::IFE) needed = std::max({needed, in.else_slot, in.end_slot});
        if (in.op == Op::LOOP || in.op == Op::REP) needed = std::max(needed, in.end_slot);
        if (in.slot + 1 >= needed && (in.end || (in.op == Op::RET && !is_conditional(in)))) break;
    }
    open.erase(slot);
}

void Translator::routine(uint32_t slot, Id function) {
    in_routine_ = slot != 0;
    at(slot);
    const Instruction& last = program_.back();
    w_.begin_function(function);
    const uint32_t end = (last.constant_slot == kNone ? last.slot : last.constant_slot) + 1;
    if (range(slot, end, nullptr)) w_.op(OpReturn, {});
    w_.end_function();
}

bool Translator::range(uint32_t from, uint32_t to, const Loop* around) {
    for (uint32_t slot = from; slot < to;) {
        const Instruction& in = at(slot);
        slot = (in.constant_slot == kNone ? in.slot : in.constant_slot) + 1;
        if (slot > to) fail(where(in) + " lies across the end of a choice or a loop");
        const Id go = in.op == Op::BRK || in.op == Op::RET ? taken(in) : 0;
        bool goes_on = true;
        switch (in.op) {
            case Op::IFE: choice(in, to, around, goes_on); slot = in.end_slot; break;
            case Op::LOOP: case Op::REP: loop(in, to); slot = in.end_slot; break;
            case Op::CAL: call(in); break;
            case Op::BRK: case Op::RET: {
                if (in.op == Op::BRK && !around) fail(where(in) + " is in no loop");
                if (!in.condition) break;                                 // it never goes
                const Id meet = go ? w_.new_id() : 0;
                if (go) {
                    const Id leave = w_.new_id();
                    w_.fork(go, leave, meet, meet);
                    w_.label(leave);
                }
                if (in.op == Op::BRK) w_.go(around->leave);
                else w_.op(OpReturn, {});
                if (go) w_.label(meet);
                else goes_on = false;
                break;
            }
            default: operate(in); break;
        }
        if (!goes_on) return false;
        if (in.end && in.op != Op::RET) {                                 // the program is over, wherever this is
            if (in.op == Op::IFE || in.op == Op::LOOP || in.op == Op::REP || in.op == Op::CAL) fail(where(in) + " has the end bit");
            if (in_routine_) {
                if (!over_) over_ = w_.register_of(w_.t_uint());
                w_.store(over_, w_.u32(1));
            }
            w_.op(OpReturn, {});
            return false;
        }
        if (in.end) { w_.op(OpReturn, {}); return false; }                // a return that may not go, and nothing behind it
    }
    return true;
}

void Translator::choice(const Instruction& in, uint32_t end, const Loop* around, bool& goes_on) {
    if (in.else_slot <= in.slot || in.end_slot < in.else_slot || in.end_slot > end) fail(where(in) + " goes to slots " + std::to_string(in.else_slot) + " and " + std::to_string(in.end_slot));
    const bool has_other = in.end_slot > in.else_slot;
    Id go = taken(in);
    if (!go) go = w_.constant(OpConstantTrue, w_.t_bool(), {});
    const Id yes = w_.new_id(), meet = w_.new_id(), no = has_other ? w_.new_id() : meet;
    w_.fork(go, yes, no, meet);
    w_.label(yes);
    goes_on = range(in.slot + 1, in.else_slot, around);
    if (goes_on) w_.go(meet);
    if (has_other) {
        w_.label(no);
        if (range(in.else_slot, in.end_slot, around)) { w_.go(meet); goes_on = true; }
    } else goes_on = true;
    w_.label(meet);
    if (!goes_on) w_.op(OpUnreachable, {});
}

// LOOP has a counter that instructions can use to choose a coordinate, and puts back the one of the loop around it; REP only repeats.
void Translator::loop(const Instruction& in, uint32_t end) {
    if (in.end_slot <= in.slot || in.end_slot > end) fail(where(in) + " goes to slot " + std::to_string(in.end_slot));
    if (is_conditional(in)) fail(where(in) + " has a condition");
    const bool counts = in.op == Op::LOOP;
    const Id done = w_.register_of(w_.t_uint());
    if (!counter_ && counts) counter_ = w_.register_of(w_.t_int());
    const Id before = counts ? w_.load(w_.t_int(), counter_) : 0;
    w_.store(done, w_.u32(0));
    if (counts) w_.store(counter_, w_.i32(in.initial));

    const Id head = w_.new_id(), test = w_.new_id(), begin = w_.new_id(), onward = w_.new_id(), leave = w_.new_id();
    w_.go(head);
    w_.label(head);
    w_.op(OpLoopMerge, {leave, onward, 0});
    w_.go(test);
    w_.label(test);
    w_.op(OpBranchConditional, {w_.pure(OpULessThan, w_.t_bool(), {w_.load(w_.t_uint(), done), w_.u32(in.count)}), begin, leave});
    w_.label(begin);
    const Loop inside{leave, onward};
    if (range(in.slot + 1, in.end_slot, &inside)) w_.go(onward);
    w_.label(onward);
    w_.store(done, w_.pure(OpIAdd, w_.t_uint(), {w_.load(w_.t_uint(), done), w_.u32(1)}));
    if (counts) w_.store(counter_, w_.pure(OpIAdd, w_.t_int(), {w_.load(w_.t_int(), counter_), w_.i32(in.increment)}));
    w_.go(head);
    w_.label(leave);
    if (counts) w_.store(counter_, before);
}

void Translator::call(const Instruction& in) {
    if (!in.condition) return;
    Id& function = functions_[in.else_slot];
    if (!function) { function = w_.new_id(); to_write_.push_back(in.else_slot); }
    const Id go = taken(in), leave = go ? w_.new_id() : 0, meet = go ? w_.new_id() : 0;
    if (go) { w_.fork(go, leave, meet, meet); w_.label(leave); }
    w_.call(function);
    if (go) { w_.go(meet); w_.label(meet); }
    if (!ends_in_routine_) return;
    if (!over_) over_ = w_.register_of(w_.t_uint());
    const Id stop = w_.new_id(), after = w_.new_id();
    w_.fork(w_.pure(OpINotEqual, w_.t_bool(), {w_.load(w_.t_uint(), over_), w_.u32(0)}), stop, after, after);
    w_.label(stop);
    w_.op(OpReturn, {});
    w_.label(after);
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
