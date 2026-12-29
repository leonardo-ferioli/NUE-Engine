// Loops, jumps on boolean constants, and subroutines, which are written out where they are called.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

Id Translator::loop_index() {
    for (size_t n = loops_.size(); n-- > 0;) if (loops_[n].has_index) return c_.as_i(c_.load(loops_[n].index));
    return c_.i(0);
}
Id Translator::loop_constant(uint32_t n) { return layer(16 + (n & 31)); }

// LOOP_START has a counter and the index aL that it moves; _NO_AL has the counter, _DX10 neither: only a break ends it. A pixel that is not active when the loop starts does not go
// round, and one that returns from a subroutine inside of the loop is not active in its level of the stack any more.
size_t Translator::loop(size_t at, size_t end) {
    const auto& cf = running_->cf;
    const Cf& c = cf[at];
    size_t last = at + 1;
    for (int nested = 1; last < end; ++last) {
        if (cf[last].kind != CfKind::Flow) continue;
        if (cf[last].op == cf::LOOP_START || cf[last].op == cf::LOOP_START_NO_AL || cf[last].op == cf::LOOP_START_DX10) ++nested;
        if (cf[last].op == cf::LOOP_END && !--nested) break;
    }
    if (last >= end) stop("CF %u: a loop without its LOOP_END", c.index);
    push();
    const size_t level = depth_ - 1;
    const bool counted = c.op != cf::LOOP_START_DX10;
    Loop l{c_.new_label(), c_.new_label(), {}, c.op == cf::LOOP_START};
    Cell left;
    Id step = 0;
    if (counted) {
        const Id n = loop_constant(c.constant);
        left = c_.cell(c_.t_u, c_.u(0));
        c_.store(left, c_.field_u(n, 0, 12));
        if (l.has_index) {
            l.index = c_.cell(c_.t_u, c_.u(0));
            c_.store(l.index, c_.field_u(n, 12, 12));
            step = c_.i_bits(c_.field_i(n, 24, 8));
        }
    }
    loops_.push_back(l);
    const Id header = c_.new_label(), body = c_.new_label();
    c_.label(header);
    c_.m.op(OpLoopMerge, {l.merge, l.next, 0});
    c_.branch(body);
    c_.label(body);
    Id goes_on = c_.load(stack_[level].state);
    if (counted) goes_on = c_.and_b(goes_on, c_.op_b(OpINotEqual, c_.load(left), c_.u(0)));
    c_.leave_if(c_.not_b(goes_on), l.merge);
    c_.store(active_, c_.truth(true));
    certain_ = true;

    run_range(at + 1, last);
    if (finished_ || returned_) stop("CF %u: the program ends inside of a loop", c.index);
    leave_guard();
    check_same_level(level + 1, "a loop");

    c_.label(l.next);
    if (counted) c_.store(left, c_.op_u(OpISub, c_.load(left), c_.u(1)));
    if (l.has_index) c_.store(loops_.back().index, c_.op_u(OpIAdd, c_.load(loops_.back().index), step));
    c_.branch(header);
    c_.label(l.merge);
    loops_.pop_back();
    pop(1);
    return last + 1;
}

void Translator::leave_loop(const Cf& c, bool goes_on) {
    if (loops_.empty() || (!frames_.empty() && loops_.size() == frames_.back().loops)) stop("%s outside of a loop", cf_name(c.op));
    enter_guard();
    const Id p = passes(c), to = goes_on ? loops_.back().next : loops_.back().merge;
    c_.leave_if(p ? p : c_.truth(true), to);
}

// With the condition ACTIVE a jump only saves time: nobody would do anything on the way. One on a boolean constant chooses between two ways, and pops when it is taken.
size_t Translator::jump(size_t at, size_t end, uint32_t pops) {
    const Cf& c = running_->cf[at];
    if (c.condition == 0) return at + 1;
    const size_t target = position(c.address);
    if (target <= at || target > end) stop("CF %u: a jump out of its loop or subroutine", c.index);
    leave_guard();
    if (c.condition == 1) { pop(pops); return target; }
    const size_t depth = depth_;
    const bool certain = certain_;
    std::vector<bool> levels;
    for (const Level& l : stack_) levels.push_back(l.certain);

    const Code::If way = c_.begin_if(passes(c), true);
    ++regions_;
    run_range(at + 1, target);
    if (finished_ || returned_) stop("CF %u: the program ends on one side of a jump", c.index);
    leave_guard();
    --regions_;
    const size_t after = depth_;
    const bool certain_after = certain_;
    c_.begin_else(way);
    depth_ = depth;
    certain_ = certain;
    std::vector<bool> levels_after;
    for (const Level& l : stack_) levels_after.push_back(l.certain);
    for (size_t n = 0; n < levels.size(); ++n) stack_[n].certain = levels[n];
    pop(pops);
    check_same_level(after, "a jump");
    c_.end_if(way);
    // Both ways have stored who is active, and what is in the levels. What is certain is what is so on both.
    certain_ = certain_ && certain_after;
    for (size_t n = 0; n < levels.size(); ++n) stack_[n].certain = stack_[n].certain && levels_after[n];
    return target;
}

void Translator::call(const Cf& c) {
    for (const Frame& f : frames_) if (f.target == c.address) stop("CF %u: a subroutine that calls itself", c.index);
    if (frames_.size() >= 32) stop("CF %u: more than 32 subroutines inside of each other", c.index);
    push();
    if (const Id p = passes(c)) keep_active(p);
    const size_t start = position(c.address);
    if (start >= running_->cf.size() || running_->cf[start].index != c.address) stop("CF %u: CALL to %u, where there is no instruction", c.index, c.address);
    frames_.push_back({depth_, loops_.size(), c.address, regions_});
    run_range(start, running_->cf.size());
    if (!returned_) stop("CF %u: a subroutine without its RETURN", c.index);
    returned_ = false;
    leave_guard();
    check_same_level(frames_.back().depth, "a subroutine");
    frames_.pop_back();
    pop(1);
}

void Translator::give_back(const Cf& c) {
    if (frames_.empty()) stop("CF %u: a RETURN outside of a subroutine", c.index);
    const Frame& f = frames_.back();
    if (c.condition == 0 && depth_ == f.depth && loops_.size() == f.loops && regions_ == f.regions) {      // the last one, for all who are still here
        returned_ = true;
        return;
    }
    // Who leaves is not active in any level that the subroutine has added.
    enter_guard();
    const Id p = passes(c), stays = p ? c_.not_b(p) : c_.truth(false);
    for (size_t n = f.depth; n < depth_; ++n) {
        c_.store(stack_[n].state, stack_[n].certain ? stays : c_.and_b(c_.load(stack_[n].state), stays));
        stack_[n].certain = false;
    }
    if (loops_.size() > f.loops) c_.leave_if(c_.not_b(stays), loops_.back().merge);
    else keep_active(stays);
}

}  // namespace nue::legacy::wiiu::latte::translation
