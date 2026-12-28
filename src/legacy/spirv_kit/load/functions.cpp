// Functions, cut into blocks.
#include "load/reader.hpp"

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint32_t kLargestFrame = 1 << 24;                          // words

bool ends_block(uint32_t op) {
    return op == OpBranch || op == OpBranchConditional || op == OpSwitch || op == OpKill || op == OpReturn || op == OpReturnValue || op == OpUnreachable || op == OpTerminateInvocation;
}

}  // namespace

void Reader::function(const Instruction& in) {
    const Id type = in.args[1];
    if (!p_.is(type, What::Type) || p_.type(type).kind != Kind::Function) refuse(in, p_.show(type) + " is no function type");
    if (p_.type(type).element != in.type) refuse(in, "it returns a " + p_.describe(in.type) + ", its type says " + p_.describe(p_.type(type).element));
    const uint32_t number = uint32_t(p_.routines.size());
    IdInfo& info = define(in, in.result, What::Routine);
    info.type = type;
    info.routine = number;
    routine_ = &p_.routines.emplace_back();
    routine_->id = in.result;
    routine_->type = type;
    routine_->returns = in.type;
    routine_->at = in.at;
    in_block_ = false;
}

void Reader::local_value(const Instruction& in) {
    IdInfo& info = define(in, in.result, What::Value);
    info.type = in.type;
    info.slot = routine_->words;
    info.routine = uint32_t(p_.routines.size() - 1);
    routine_->words += p_.type(in.type).words;
    if (routine_->words > kLargestFrame) refuse(in, "the values of " + p_.show(routine_->id) + " are too large for the evaluator");
}

void Reader::in_function(const Instruction& in) {
    Routine& r = *routine_;
    if (in.op == OpFunction) refuse(in, "inside function " + p_.show(r.id));
    if (in.op == OpFunctionEnd) { end_function(in); return; }
    if (in.op == OpFunctionParameter) {
        const auto& wanted = p_.type(r.type).members;
        if (!r.blocks.empty()) refuse(in, "after the first block");
        if (r.parameters.size() >= wanted.size()) refuse(in, "one more than the function's type has");
        if (in.type != wanted[r.parameters.size()]) refuse(in, "a " + p_.describe(in.type) + ", the function's type says " + p_.describe(wanted[r.parameters.size()]));
        local_value(in);
        r.parameters.push_back(in.result);
        return;
    }
    if (in.op == OpLabel) {
        if (in_block_) refuse(in, "block " + p_.show(r.blocks.back().label) + " has not ended");
        IdInfo& info = define(in, in.result, What::Label);
        info.slot = uint32_t(r.blocks.size());
        info.routine = uint32_t(p_.routines.size() - 1);
        Block& b = r.blocks.emplace_back();
        b.label = in.result;
        b.at = in.at;
        b.first = uint32_t(r.code.size());
        in_block_ = true;
        return;
    }
    if (stands_in_front(in.op)) refuse(in, "inside a function");
    if (!in_block_) refuse(in, r.blocks.empty() ? "before the first block" : "after the end of a block, without an OpLabel");
    Block& b = r.blocks.back();
    const uint32_t number = uint32_t(r.code.size()), before = number > b.first ? r.code.back().op : uint32_t(OpLabel);
    if (before == OpLoopMerge && in.op != OpBranch && in.op != OpBranchConditional) refuse(in, "between OpLoopMerge and its branch");
    if (before == OpSelectionMerge && in.op != OpBranchConditional && in.op != OpSwitch) refuse(in, "between OpSelectionMerge and its branch");
    if (in.op == OpPhi && before != OpLabel && before != OpPhi) refuse(in, "not at the beginning of its block");
    if (in.op == OpVariable) {
        if (r.blocks.size() != 1 || (before != OpLabel && before != OpVariable)) refuse(in, "not at the beginning of the function");
        r.variables.push_back(number);
    }
    if (in.op == OpFunctionCall) r.calls.push_back(number);
    if (in.op == OpLoopMerge) { b.merge = in.args[0]; b.proceed = in.args[1]; }
    if (in.op == OpSelectionMerge) b.merge = in.args[0];
    if (in.result) local_value(in);
    r.code.push_back(in);
    if (ends_block(in.op)) { b.last = number; in_block_ = false; }
}

void Reader::end_function(const Instruction& in) {
    Routine& r = *routine_;
    if (r.blocks.empty()) refuse(in, "function " + p_.show(r.id) + " has no block");
    if (in_block_) refuse(in, "block " + p_.show(r.blocks.back().label) + " has not ended");
    if (r.parameters.size() != p_.type(r.type).members.size()) refuse(in, "function " + p_.show(r.id) + " has fewer parameters than its type");
    const uint32_t self = uint32_t(p_.routines.size() - 1);
    const auto block = [&](const Instruction& from, Id label) {
        if (!p_.is(label, What::Label) || p_.ids[label].routine != self) fail(from, p_.show(label) + " is no block of this function");
        if (!p_.ids[label].slot) fail(from, "goes to the first block of the function");
        return p_.ids[label].slot;
    };
    for (Block& b : r.blocks) {
        const Instruction& last = r.code[b.last];
        if (b.merge) {
            const Instruction& merge = r.code[b.last - 1];
            block(merge, b.merge);
            if (b.proceed) block(merge, b.proceed);
        }
        if (last.op == OpBranch) b.next = {block(last, last.args[0])};
        else if (last.op == OpBranchConditional) b.next = {block(last, last.args[1]), block(last, last.args[2])};
        else if (last.op == OpSwitch) {
            b.next = {block(last, last.args[1])};
            for (size_t i = 3; i < last.args.size(); i += 2) b.next.push_back(block(last, last.args[i]));
        }
    }
    routine_ = nullptr;
}

}  // namespace nue::legacy::spirv::detail
