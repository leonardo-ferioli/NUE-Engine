// Branches, loops and subroutines. A branch and the vector operation beside it both see the registers as they were before the instruction.
#include "shaders/vertex/translator.hpp"

#include <algorithm>

namespace nue::legacy::ps3::rsx::shaders::vertex {
using namespace spirv;
using What = Node::What;

namespace {
constexpr uint32_t kFinished = 0xffffffff;            // no stretch has this slot
}

Id Translator::taken(const Instruction& in) {
    if (in.scalar == Scalar::BRB || in.scalar == Scalar::CLB) {
        const Id bits = w_.extract(w_.t_uint(), resources_.uniform(Singles), 1);
        const Id bit = w_.pure(OpBitwiseAnd, w_.t_uint(), {bits, w_.u32(1u << in.boolean)});
        return w_.pure(in.boolean_sense ? OpINotEqual : OpIEqual, w_.t_bool(), {bit, w_.u32(0)});
    }
    if (!is_conditional(in)) return 0;
    return w_.pure(OpAny, w_.t_bool(), {condition(in)});
}

void Translator::routine(const Body& b, Id function) {
    w_.begin_function(function);
    if (body(b, 0, 0)) w_.op(OpReturn, {});
    w_.end_function();
}

bool Translator::body(const Body& b, Id merge, Id proceed) {
    for (const Node& n : b) {
        if (n.what == What::Straight) {
            for (uint32_t slot = n.from; slot < n.to; ++slot) operate(program_.at(slot));
            continue;
        }
        if (n.what == What::Loop) {
            const Id head = w_.new_id(), begin = w_.new_id(), after = w_.new_id(), onward = w_.new_id();
            w_.go(head);
            w_.label(head);
            w_.op(OpLoopMerge, {after, onward, 0});
            w_.go(begin);
            w_.label(begin);
            if (body(n.stay, after, onward)) w_.go(after);
            w_.label(onward);
            w_.go(head);
            w_.label(after);
            continue;
        }
        if (n.what == What::Finish) { w_.op(OpReturn, {}); return false; }

        const Instruction& in = program_.at(n.from);
        const Id go = taken(in);
        operate(in);
        if (n.what == What::Choice) {
            const Id stay = w_.new_id(), meet = w_.new_id(), leave = n.leave.empty() ? meet : w_.new_id();
            w_.fork(go, leave, stay, meet);
            w_.label(stay);
            bool meets = body(n.stay, merge, proceed);
            if (meets) w_.go(meet);
            if (n.leave.empty()) meets = true;
            else {
                w_.label(leave);
                if (body(n.leave, merge, proceed)) { w_.go(meet); meets = true; }
            }
            w_.label(meet);
            if (!meets) { w_.op(OpUnreachable, {}); return false; }
            continue;
        }
        const Id leave = go ? w_.new_id() : 0, meet = go ? w_.new_id() : 0;
        if (go) { w_.fork(go, leave, meet, meet); w_.label(leave); }
        switch (n.what) {
            case What::Break: w_.go(merge); break;
            case What::Continue: w_.go(proceed); break;
            case What::Return: w_.op(OpReturn, {}); break;
            default: w_.call(functions_.at(n.to)); if (go) w_.go(meet); break;          // Call
        }
        if (go) w_.label(meet);
        else if (n.what != What::Call) return false;
    }
    return true;
}

// while (true) switch (next) { case 12: ...; next = 15; break;  case 15: ... default: return; }
void Translator::dispatcher(const std::vector<uint32_t>& stretches, Id function) {
    next_ = w_.register_of(w_.t_uint(), w_.u32(program_.start));
    return_stack_ = w_.register_of(w_.t_array(w_.t_uint(), kStack));
    return_depth_ = w_.register_of(w_.t_uint());
    w_.begin_function(function);
    const Id head = w_.new_id(), pick = w_.new_id(), other = w_.new_id(), meet = w_.new_id(), onward = w_.new_id(), after = w_.new_id();
    w_.go(head);
    w_.label(head);
    w_.op(OpLoopMerge, {after, onward, 0});
    w_.go(pick);
    w_.label(pick);
    Module::Words cases{w_.load(w_.t_uint(), next_), other};
    std::vector<Id> blocks;
    for (const uint32_t slot : stretches) {
        blocks.push_back(w_.new_id());
        cases.push_back(slot);
        cases.push_back(blocks.back());
    }
    w_.op(OpSelectionMerge, {meet, 0});
    w_.op(OpSwitch, cases);
    for (size_t i = 0; i < stretches.size(); ++i) {
        w_.label(blocks[i]);
        const Id next = stretch(stretches[i], stretches);
        w_.store(next_, next);
        w_.go(meet);
    }
    w_.label(other);
    w_.go(after);
    w_.label(meet);
    w_.go(onward);
    w_.label(onward);
    w_.go(head);
    w_.label(after);
    w_.op(OpReturn, {});
    w_.end_function();
}

Id Translator::stretch(uint32_t from, const std::vector<uint32_t>& stretches) {
    const Id one = w_.u32(1), type = w_.t_uint();
    const auto choose = [&](Id go, Id yes, Id no) { return go ? w_.pure(OpSelect, type, {go, yes, no}) : yes; };
    const auto stacked = [&](Id depth) { return w_.at(Private, type, return_stack_, {w_.pure(OpBitwiseAnd, type, {depth, w_.u32(kStack - 1)})}); };
    for (uint32_t slot = from;; ++slot) {
        if (!program_.has(slot) || (slot != from && std::binary_search(stretches.begin(), stretches.end(), slot))) return w_.u32(slot);
        const Instruction& in = program_.at(slot);
        const Flow way = never_taken(in) ? Flow::None : flow(in);
        if (way == Flow::None) {
            operate(in);
            if (in.end) return w_.u32(kFinished);
            continue;
        }
        const Id go = taken(in), stay = w_.u32(in.end ? kFinished : slot + 1);
        const Id target = way == Flow::ComputedJump ? w_.pure(OpBitcast, type, {address(in, 0)}) : w_.u32(in.target);
        operate(in);
        if (way == Flow::Jump || way == Flow::ComputedJump) return choose(go, target, stay);
        const Id depth = w_.load(type, return_depth_);
        if (way == Flow::Call) {
            w_.store(stacked(depth), stay);
            w_.store(return_depth_, choose(go, w_.pure(OpIAdd, type, {depth, one}), depth));
            return choose(go, target, stay);
        }
        // A return with nothing to return to ends the program.
        const Id less = w_.pure(OpISub, type, {depth, one}), called = w_.pure(OpINotEqual, w_.t_bool(), {depth, w_.u32(0)});
        const Id back = w_.pure(OpSelect, type, {called, w_.load(type, stacked(less)), w_.u32(kFinished)});
        w_.store(return_depth_, choose(go ? w_.both(go, called) : called, less, depth));
        return choose(go, back, stay);
    }
}

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
