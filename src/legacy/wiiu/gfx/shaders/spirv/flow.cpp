// Control flow. The console runs a clause for a group of pixels with a mask of those that take part, keeps masks on a stack, and jumps only when nobody is left. Here each pixel runs
// alone: its bit of the mask is a variable, clauses are inside of an `if` on it, and the stack is a variable for each level, because the depth at each instruction is known.
// `certain_` and Level::certain say that the bit is known to be 1, so that a program without conditions has none here either.
#include "shaders/spirv/translator.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte::translation {

void Translator::enter_guard() {
    if (guarded_ || certain_) return;
    guard_ = c_.begin_if(c_.load(active_));
    guarded_ = true;
}
void Translator::leave_guard() {
    if (!guarded_) return;
    c_.end_if(guard_);
    guarded_ = false;
}

void Translator::keep_active(Id condition) {
    c_.store(active_, guarded_ || certain_ ? condition : c_.and_b(c_.load(active_), condition));
    certain_ = false;
    leave_guard();
}

void Translator::push() {
    leave_guard();
    if (depth_ == stack_.size()) stack_.push_back({c_.cell(c_.t_b, c_.truth(false)), false});
    Level& level = stack_[depth_++];
    c_.store(level.state, certain_ ? c_.truth(true) : c_.load(active_));
    level.certain = certain_;
}
void Translator::pop(uint32_t count) {
    leave_guard();
    if (!count) return;
    if (count > depth_ || (!frames_.empty() && depth_ - count < frames_.back().depth)) stop("a POP takes more from the stack than there is");
    depth_ -= count;
    Level& level = stack_[depth_];
    certain_ = level.certain;
    c_.store(active_, certain_ ? c_.truth(true) : c_.load(level.state));
}
// Those who were active at the last PUSH and are not now. With a condition only those who pass it change sides.
void Translator::otherwise(uint32_t count, Id condition) {
    pop(count);
    if (!depth_) stop("an ELSE without a PUSH before it");
    Level& level = stack_[depth_ - 1];
    const Id now = certain_ ? c_.truth(true) : c_.load(active_), other = c_.not_b(now);
    const Id turned = level.certain ? other : c_.and_b(c_.load(level.state), other);
    c_.store(active_, condition ? c_.select_b(condition, turned, now) : turned);
    certain_ = false;
}
void Translator::check_same_level(size_t depth, const char* what) const {
    if (depth_ != depth) stop("%s: its two ends are at different depths of the stack", what);
}

Id Translator::passes(const Cf& c) {
    if (c.condition == 0) return 0;
    if (c.condition == 1) return c_.truth(false);
    const Id bit = c_.op_u(OpBitwiseAnd, layer(6), c_.u(1u << (c.constant & 31)));
    return c_.op_b(c.condition == 2 ? OpINotEqual : OpIEqual, bit, c_.u(0));
}

void Translator::alu_clause(const Cf& c) {
    const auto decides = [&] {
        for (const Group& g : c.alu.groups) for (const Alu& i : g.instructions) if (!i.three && i.update_execute) return true;
        return false;
    };
    if (c.op == clause::PUSH_BEFORE || (c.op == clause::ELSE_AFTER && decides())) push();
    enter_guard();
    clause_begin(c.alu);
    for (const Group& g : c.alu.groups) group(g);
    clause_ = nullptr;
    if (c.op == clause::BREAK || c.op == clause::CONTINUE) {               // who fails the test leaves
        if (loops_.empty()) stop("%s outside of a loop", clause_name(c.op));
        if (pending_) c_.leave_if(c_.not_b(pending_), c.op == clause::BREAK ? loops_.back().merge : loops_.back().next);
        return;
    }
    if (pending_) keep_active(pending_);
    if (c.op == clause::POP_AFTER) pop(1);
    if (c.op == clause::POP2_AFTER) pop(2);
    if (c.op == clause::ELSE_AFTER) otherwise(0, 0);
}

size_t Translator::position(uint32_t index) const {
    const auto& cf = running_->cf;
    const auto it = std::lower_bound(cf.begin(), cf.end(), index, [](const Cf& c, uint32_t n) { return c.index < n; });
    return size_t(it - cf.begin());
}

size_t Translator::run_range(size_t at, size_t end) {
    while (at < end && !finished_ && !returned_) at = flow(at, end);
    return at;
}

size_t Translator::flow(size_t at, size_t end) {
    const Cf& c = running_->cf[at];
    size_t next = at + 1;
    switch (c.kind) {
        case CfKind::Alu: alu_clause(c); break;
        case CfKind::Fetch:
            enter_guard();
            for (const FetchInstruction& f : c.fetch) { if (f.is_memory) memory_read(f.memory); else if (f.is_vertex) buffer_instruction(f.vertex); else texture_instruction(f.texture); }
            break;
        case CfKind::Export: enter_guard(); memory(c); break;
        case CfKind::Flow:
            switch (c.op) {
                case cf::NOP: case cf::WAIT_ACK: break;
                case cf::PUSH: push(); if (const Id p = passes(c)) keep_active(p); break;
                case cf::ELSE: { leave_guard(); const Id p = passes(c); otherwise(c.pop, p); break; }
                case cf::POP: pop(c.pop); if (const Id p = passes(c)) keep_active(p); break;
                case cf::POP_PUSH: pop(c.pop); push(); if (const Id p = passes(c)) keep_active(p); break;
                case cf::JUMP: next = jump(at, end, c.pop); break;
                case cf::POP_JUMP: pop(c.pop); next = jump(at, end, 0); break;
                case cf::LOOP_START: case cf::LOOP_START_NO_AL: case cf::LOOP_START_DX10: next = loop(at, end); break;
                case cf::LOOP_END: stop("a LOOP_END without its LOOP_START");
                case cf::LOOP_BREAK: leave_loop(c, false); break;
                case cf::LOOP_CONTINUE: leave_loop(c, true); break;
                case cf::CALL: call(c); break;
                case cf::RETURN: give_back(c); break;
                case cf::CALL_FS: fetch_attributes(); break;
                case cf::EMIT_VERTEX: case cf::EMIT_CUT_VERTEX: case cf::CUT_VERTEX: enter_guard(); emit(c.op != cf::CUT_VERTEX, c.op != cf::EMIT_VERTEX); break;
                case cf::KILL:
                    if (!is_pixel()) break;
                    enter_guard();
                    { const Id p = passes(c); kill(p ? p : c_.truth(true)); }
                    break;
                case cf::END_PROGRAM: finished_ = true; break;
                default: stop("%s is not translated", cf_name(c.op));          // PUSH_ELSE, POP_PUSH_ELSE: which level the ELSE looks at is not described
            }
            break;
    }
    if (c.last) finished_ = true;
    return next;
}

void Translator::memory(const Cf& c) {
    const Export& e = c.exports;
    switch (e.op) {
        case mem::EXPORT: case mem::EXPORT_DONE: export_registers(e); return;
        case mem::RING: ring_write(e); return;
        case mem::SCRATCH: scratch_export(e); return;
        case mem::STREAM0: case mem::STREAM1: case mem::STREAM2: case mem::STREAM3: stream_write(e); return;
        default: stop("%s is not translated", memory_name(e.op));              // REDUCTION, MEM_EXPORT
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
