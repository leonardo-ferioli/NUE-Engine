// The way through the blocks: starting, branching, calling, ending.
#include "run/machine.hpp"

#include "isa/opcodes.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {
namespace {
constexpr size_t kMostNotes = 16;
}

Machine::Machine(const Program& p, Invocation& io) : p_(p), io_(io) {
    io.outputs.clear();
    io.second_outputs.clear();
    io.builtin_outputs.clear();
    io.written.clear();
    io.undefined.clear();
    io.clip_distance.clear();
    io.position = {};
    io.point_size = 1;
    io.depth = -1;
    io.discarded = false;
    for (const Variable& v : p.variables) {
        Object o;
        o.first = uint32_t(memory_.size());
        o.variable = &v;
        o.buffer = v.storage == Uniform || v.storage == StorageBuffer;
        if (o.buffer) {
            const auto it = io.buffers.find(v.binding);
            if (it != io.buffers.end()) o.bytes = &it->second;
        } else if (v.storage != UniformConstant) {
            memory_.resize(memory_.size() + p.type(v.type).words);
            if (v.initializer) std::copy_n(value(v.initializer), p.type(v.type).words, memory_.data() + o.first);
        }
        objects_.push_back(o);
    }
    stored_.assign(memory_.size(), 0);
    take_inputs();
    enter(p.routines[p.entry]);
}

void Machine::enter(const Routine& r) {
    Frame f;
    f.routine = &r;
    f.next = r.blocks[0].first;
    f.base = registers_.size();
    f.objects = objects_.size();
    f.memory = memory_.size();
    registers_.resize(f.base + r.words);
    frames_.push_back(f);
}

Machine::State Machine::run() {
    waiting_ = false;
    while (!ended_) {
        Frame& f = frames_.back();
        const Instruction& in = f.routine->code[f.next];
        if (++steps_ > io_.step_limit) fail(in, "more than " + std::to_string(io_.step_limit) + " instructions: a loop without an end");
        ++f.next;                                             // a branch or a call sets it anew
        step(in);
        if (waiting_) { --frames_.back().next; return State::Derivative; }
    }
    return State::Done;
}

void Machine::step(const Instruction& in) {
    if (floats(in) || integers(in) || composite(in) || memory(in) || logic(in) || flow(in) || bits(in) || extended(in) || image(in) || matrix(in) || derivative(in) || wide(in)) return;
    fail(in, "is not known to the evaluator");
}

bool Machine::flow(const Instruction& in) {
    switch (in.op) {
        case OpBranch: jump(in, in.args[0]); return true;
        case OpBranchConditional: jump(in, in.args[*arg(in, 1) ? 1 : 2]); return true;
        case OpSwitch: {
            const uint32_t chosen = *arg(in, 1);
            Id to = in.args[1];
            for (size_t i = 2; i + 1 < in.args.size(); i += 2) if (in.args[i] == chosen) { to = in.args[i + 1]; break; }
            jump(in, to);
            return true;
        }
        case OpSelectionMerge: case OpLoopMerge: return true;
        case OpFunctionCall: call(in); return true;
        case OpReturn: leave(in, nullptr); return true;
        case OpReturnValue: leave(in, arg(in, 1)); return true;
        case OpKill: case OpTerminateInvocation: io_.discarded = true; ended_ = true; return true;
        case OpDemoteToHelperInvocation: io_.discarded = helper_ = true; return true;
        case OpIsHelperInvocation: *out(in) = helper_; return true;
        case OpUnreachable: fail(in, "is reached");
        case OpControlBarrier: case OpMemoryBarrier: return true;     // one invocation waits for nobody
        default: return false;
    }
}

// All OpPhi of the block that comes read their values before any of them is written: one may read what another writes.
void Machine::jump(const Instruction& from, Id to) {
    Frame& f = frames_.back();
    const Block& left = f.routine->blocks[f.block];
    f.block = p_.ids[to].slot;
    const Block& here = f.routine->blocks[f.block];
    f.next = here.first;
    while (!f.loops.empty() && f.routine->blocks[f.loops.back().header].merge == here.label) f.loops.pop_back();
    if (here.proceed) {
        if (!f.loops.empty() && f.loops.back().header == f.block) ++f.loops.back().turns;
        else f.loops.push_back({f.block, 0});
    }
    scratch_.clear();
    uint32_t end = f.next;
    for (; f.routine->code[end].op == OpPhi; ++end) {
        const Instruction& phi = f.routine->code[end];
        Id chosen = 0;
        for (size_t i = 0; i + 1 < phi.args.size(); i += 2) if (phi.args[i + 1] == left.label) chosen = phi.args[i];
        if (!chosen) fail(from, "goes to a block whose OpPhi does not name " + p_.show(left.label));
        const uint32_t* v = value(chosen);
        scratch_.insert(scratch_.end(), v, v + width(phi.type));
    }
    size_t at = 0;
    for (; f.next < end; ++f.next) {
        const Instruction& phi = f.routine->code[f.next];
        std::copy_n(scratch_.data() + at, width(phi.type), out(phi));
        at += width(phi.type);
    }
}

void Machine::call(const Instruction& in) {
    const Routine& r = p_.routines[p_.ids[in.args[0]].routine];
    scratch_.clear();
    for (size_t i = 1; i < in.args.size(); ++i) {
        const uint32_t* v = value(in.args[i]);
        scratch_.insert(scratch_.end(), v, v + width(p_.ids[in.args[i]].type));
    }
    enter(r);                                                 // parameters are the first values of a frame, in their order
    std::copy(scratch_.begin(), scratch_.end(), registers_.begin() + ptrdiff_t(frames_.back().base));
}

void Machine::leave(const Instruction& in, const uint32_t* returned) {
    if (frames_.size() == 1) { ended_ = true; return; }
    const Frame f = frames_.back();
    scratch_.clear();
    if (returned) scratch_.assign(returned, returned + width(p_.ids[in.args[0]].type));
    frames_.pop_back();
    registers_.resize(f.base);
    objects_.resize(f.objects);
    memory_.resize(f.memory);
    const Frame& back = frames_.back();
    const Instruction& made = back.routine->code[back.next - 1];      // the call
    if (returned) std::copy(scratch_.begin(), scratch_.end(), out(made));
}

void Machine::note(const Instruction& in, const std::string& text) {
    if (io_.undefined.size() >= kMostNotes || !noted_.insert(in.at).second) return;
    io_.undefined.push_back("word " + std::to_string(in.at) + ": " + isa::op_name(in.op) + ": " + text);
}

// ---- derivatives

// True the first time an instruction comes with these values: the machine stops, and comes back to the same instruction with the answer in dx_ and dy_.
bool Machine::stop_for_changes(const float* values, uint32_t count) {
    if (answered_) { answered_ = false; return false; }
    wanted_count_ = std::min(count, 4u);
    std::copy_n(values, wanted_count_, wanted_.begin());
    waiting_ = true;
    return true;
}

std::vector<uint32_t> Machine::position() const {
    std::vector<uint32_t> where;
    for (const Frame& f : frames_) {
        for (const Loop& l : f.loops) where.insert(where.end(), {f.routine->blocks[l.header].at, l.turns});
        where.push_back(f.routine->code[&f == &frames_.back() ? f.next : f.next - 1].at);
    }
    return where;
}

bool Machine::fine() const {
    const Frame& f = frames_.back();
    const uint32_t op = f.routine->code[f.next].op;
    return op == OpDPdxFine || op == OpDPdyFine || op == OpFwidthFine;
}

void Machine::resume(const Vec4& dx, const Vec4& dy, Changes changes) {
    const Frame& f = frames_.back();
    if (changes == Changes::Apart) note(f.routine->code[f.next], "the four pixels did not come here together: 0 is taken for the change between them");
    changes_known_ = changes == Changes::Known;
    dx_ = dx;
    dy_ = dy;
    answered_ = true;
    --steps_;                                                 // the instruction comes a second time
}

}  // namespace nue::legacy::spirv::detail
