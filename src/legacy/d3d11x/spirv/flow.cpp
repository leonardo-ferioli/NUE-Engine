// Control flow. DXBC is structured (if/else/endif, loop/endloop, switch/endswitch), so each construct becomes one SPIR-V construct.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;

Id Translator::condition(const In& in) {
    const Id v = load1(in.operands.at(0), Num::U);
    return m_.op_id(in.test_nonzero ? OpINotEqual : OpIEqual, m_.t_bool(), {v, m_.u32(0)});
}

// Opens a block that runs when `cond` holds; the caller fills it, ends it and then calls label(merge).
void Translator::begin_if_true(Id cond, Id& merge) {
    const Id yes = m_.new_id(); merge = m_.new_id();
    flush();
    m_.op(OpSelectionMerge, {merge, 0});
    m_.op(OpBranchConditional, {cond, yes, merge});
    label(yes);
}

void Translator::leave(Op kind) {   // break or continue
    for (size_t i = blocks_.size(); i-- > 0;) {
        const Block& b = blocks_[i];
        if (kind == Op::break_ && (b.kind == Op::loop || b.kind == Op::switch_)) { branch(b.merge); return; }
        if (kind == Op::continue_ && b.kind == Op::loop) { branch(b.other); return; }
    }
    fail("break or continue outside a loop");
}

void Translator::do_return() { epilogue(); m_.op(OpReturn, {}); ended_ = true; }

void Translator::do_discard() {
    out_.uses_discard = true;
    if (o_.demote_discard) { m_.capability(CapDemoteToHelperInvocation); m_.extension("SPV_EXT_demote_to_helper_invocation"); m_.op(OpDemoteToHelperInvocation, {}); return; }
    m_.op(OpKill, {}); ended_ = true;
}

void Translator::case_label(std::optional<uint32_t> value) {
    if (blocks_.empty() || blocks_.back().kind != Op::switch_) fail("case outside a switch");
    Block& b = blocks_.back();
    if (!b.label_fresh) {   // else: a second label for the same code
        b.current = m_.new_id();
        branch(b.current);  // falls into the next case when the previous one did not end
        label(b.current);
        b.label_fresh = true;
    }
    if (value) b.cases.emplace_back(*value, b.current); else b.default_label = b.current;
}

bool Translator::flow(const In& in) {
    if (in.op != Op::case_ && in.op != Op::default_ && !blocks_.empty()) blocks_.back().label_fresh = false;
    switch (in.op) {
        case Op::if_: {
            Block b; b.kind = Op::if_; b.merge = m_.new_id(); b.other = m_.new_id();
            const Id yes = m_.new_id(), c = condition(in);
            flush(); m_.op(OpSelectionMerge, {b.merge, 0}); m_.op(OpBranchConditional, {c, yes, b.other});
            label(yes); blocks_.push_back(b);
            return true;
        }
        case Op::else_: {
            if (blocks_.empty() || blocks_.back().kind != Op::if_) fail("else without if");
            Block& b = blocks_.back();
            branch(b.merge); label(b.other); b.kind = Op::else_;
            return true;
        }
        case Op::endif: {
            if (blocks_.empty() || (blocks_.back().kind != Op::if_ && blocks_.back().kind != Op::else_)) fail("endif without if");
            const Block b = blocks_.back(); blocks_.pop_back();
            branch(b.merge);
            if (b.kind == Op::if_) { label(b.other); branch(b.merge); }
            label(b.merge);
            return true;
        }
        case Op::loop: {
            Block b; b.kind = Op::loop; b.header = m_.new_id(); b.merge = m_.new_id(); b.other = m_.new_id();
            const Id body = m_.new_id();
            branch(b.header); label(b.header);
            m_.op(OpLoopMerge, {b.merge, b.other, 0}); m_.op(OpBranch, {body});
            label(body); blocks_.push_back(b);
            return true;
        }
        case Op::endloop: {
            if (blocks_.empty() || blocks_.back().kind != Op::loop) fail("endloop without loop");
            const Block b = blocks_.back(); blocks_.pop_back();
            branch(b.other); label(b.other); branch(b.header); label(b.merge);
            return true;
        }
        case Op::switch_: {
            Block b; b.kind = Op::switch_; b.merge = m_.new_id(); b.selector = load1(in.operands.at(0), Num::U);
            flush(); m_.op(OpSelectionMerge, {b.merge, 0});
            b.patch = m_.code.size();   // OpSwitch goes here once the cases are known
            ended_ = true; blocks_.push_back(b);
            return true;
        }
        case Op::case_: case_label(in.operands.at(0).immediate[0]); return true;
        case Op::default_: case_label(std::nullopt); return true;
        case Op::endswitch: {
            if (blocks_.empty() || blocks_.back().kind != Op::switch_) fail("endswitch without switch");
            const Block b = blocks_.back(); blocks_.pop_back();
            branch(b.merge);
            Words operands{b.selector, b.default_label ? b.default_label : b.merge}, word;
            for (const auto& [v, l] : b.cases) { operands.push_back(v); operands.push_back(l); }
            spv::Module::put(word, OpSwitch, operands);
            m_.code.insert(m_.code.begin() + ptrdiff_t(b.patch), word.begin(), word.end());
            label(b.merge);
            return true;
        }
        case Op::break_: leave(Op::break_); return true;
        case Op::continue_: leave(Op::continue_); return true;
        case Op::breakc: case Op::continuec: case Op::retc: case Op::discard: {
            Id merge; begin_if_true(condition(in), merge);
            if (in.op == Op::breakc) leave(Op::break_);
            else if (in.op == Op::continuec) leave(Op::continue_);
            else if (in.op == Op::retc) do_return();
            else { do_discard(); branch(merge); }
            label(merge);
            return true;
        }
        case Op::ret: do_return(); return true;
        case Op::emit_stream: case Op::cut_stream: case Op::emit_then_cut_stream:
            if (in.operands.at(0).index.at(0).offset != 0) fail("geometry shader stream other than 0");
            [[fallthrough]];
        case Op::emit: case Op::cut: case Op::emit_then_cut: {
            const bool cut_only = in.op == Op::cut || in.op == Op::cut_stream, both = in.op == Op::emit_then_cut || in.op == Op::emit_then_cut_stream;
            if (!cut_only) { epilogue(); m_.op(OpEmitVertex, {}); }
            if (cut_only || both) m_.op(OpEndPrimitive, {});
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::d3d11x
