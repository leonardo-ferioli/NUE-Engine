// Raw and structured buffers, typed storage views, group shared memory, atomics and barriers.
#include "spirv/translator.hpp"

namespace nue::d3d11x {
using namespace spv;

// first: byte address (raw) or element number (structured); byte_offset: inside the element.
Translator::Address Translator::address(const Operand& target, Id first, const Operand* byte_offset, uint32_t byte_component) {
    Address a;
    uint32_t stride;
    if (target.type == OT::ThreadGroupShared) {
        const auto it = shared_.find(target.index.at(0).offset);
        if (it == shared_.end()) fail("undeclared group shared memory");
        a.shared = true; a.pointer_base = it->second.var; stride = it->second.stride;
    } else {
        const Resource& r = resource(target);
        if (r.kind != BindingKind::StorageRead && r.kind != BindingKind::StorageBuffer) fail("raw access to a typed view");
        a.pointer_base = r.var; stride = r.stride;
    }
    const Id t = m_.t_uint();
    if (!byte_offset) a.word = m_.op_id(OpShiftRightLogical, t, {first, m_.u32(2)});
    else a.word = m_.op_id(OpIAdd, t, {m_.op_id(OpIMul, t, {first, m_.u32(stride / 4)}), m_.op_id(OpShiftRightLogical, t, {load1(*byte_offset, Num::U, byte_component), m_.u32(2)})});
    return a;
}

Id Translator::word_pointer(const Address& a, uint32_t add) {
    const Id at = add ? m_.op_id(OpIAdd, m_.t_uint(), {a.word, m_.u32(add)}) : a.word;
    if (a.shared) return m_.op_id(OpAccessChain, m_.t_ptr(Workgroup, m_.t_uint()), {a.pointer_base, at});
    return m_.op_id(OpAccessChain, m_.t_ptr(Uniform, m_.t_uint()), {a.pointer_base, m_.u32(0), at});
}

void Translator::load_words(const In& in, const Operand& target, const Address& a) {
    const Operand& d = in.operands[0];
    Words parts;
    for (uint32_t c = 0; c < 4; ++c) if (d.mask >> c & 1) parts.push_back(m_.op_id(OpLoad, m_.t_uint(), {word_pointer(a, target.swizzle[c])}));
    store(d, parts.size() == 1 ? parts[0] : m_.construct(vec(Num::U, uint32_t(parts.size())), parts), Num::U);
}

void Translator::store_words(const Operand& target, const Address& a, const Operand& value) {
    for (uint32_t c = 0; c < 4; ++c) if (target.mask >> c & 1) m_.op(OpStore, {word_pointer(a, c), load(value, 1u << c, Num::U)});
}

void Translator::atomic(const In& in) {
    const bool returns = in.op >= Op::imm_atomic_iadd;
    const size_t at = returns ? 1 : 0;
    const Operand &target = in.operands.at(at), &where = in.operands.at(at + 1);
    Id pointer; Num n = Num::U; uint32_t scope = 1;   // device
    if (target.type == OT::ThreadGroupShared) scope = 2;
    const Resource* r = target.type == OT::ThreadGroupShared ? nullptr : &resource(target);
    if (r && (r->kind == BindingKind::StorageTexture || r->kind == BindingKind::StorageTexelBuffer)) {
        n = number(r->ret);
        if (n == Num::F) fail("atomic operation on a float view");
        const Shape sh = shape(r->dim);
        pointer = m_.op_id(OpImageTexelPointer, m_.t_ptr(Image, scalar(n)), {r->var, load(where, (1u << sh.coords) - 1, Num::U), m_.u32(0)});
    } else {
        const bool structured = r ? r->stride != 0 : shared_.at(target.index.at(0).offset).stride != 0;
        pointer = word_pointer(address(target, load1(where, Num::U), structured ? &where : nullptr, 1), 0);
    }
    const Id t = scalar(n), relaxed = m_.u32(0), sc = m_.u32(scope);
    const auto value = [&](size_t i) { return load1(in.operands.at(at + 2 + i), n); };
    const auto simple = [&](uint32_t op) { return m_.op_id(op, t, {pointer, sc, relaxed, value(0)}); };
    Id v;
    switch (in.op) {
        case Op::atomic_and: case Op::imm_atomic_and: v = simple(OpAtomicAnd); break;
        case Op::atomic_or: case Op::imm_atomic_or: v = simple(OpAtomicOr); break;
        case Op::atomic_xor: case Op::imm_atomic_xor: v = simple(OpAtomicXor); break;
        case Op::atomic_iadd: case Op::imm_atomic_iadd: v = simple(OpAtomicIAdd); break;
        case Op::atomic_imax: case Op::imm_atomic_imax: v = simple(OpAtomicSMax); break;
        case Op::atomic_imin: case Op::imm_atomic_imin: v = simple(OpAtomicSMin); break;
        case Op::atomic_umax: case Op::imm_atomic_umax: v = simple(OpAtomicUMax); break;
        case Op::atomic_umin: case Op::imm_atomic_umin: v = simple(OpAtomicUMin); break;
        case Op::imm_atomic_exch: v = simple(OpAtomicExchange); break;
        case Op::atomic_cmp_store: case Op::imm_atomic_cmp_exch: { const Id cmp = value(0); v = m_.op_id(OpAtomicCompareExchange, t, {pointer, sc, relaxed, relaxed, value(1), cmp}); break; }
        default: fail("atomic opcode");
    }
    if (returns) store(in.operands[0], v, n);
}

void Translator::barrier(uint32_t flags) {
    uint32_t semantics = 0;
    if (flags & 2) semantics |= 0x100;           // group shared memory
    if (flags & 12) semantics |= 0x40 | 0x800;   // storage buffers and images
    if (semantics) semantics |= 8;               // acquire and release
    const Id memory_scope = m_.u32(flags & 8 ? 1 : 2);
    if (flags & 1) m_.op(OpControlBarrier, {m_.u32(2), memory_scope, m_.u32(semantics)});
    else if (semantics) m_.op(OpMemoryBarrier, {memory_scope, m_.u32(semantics)});
}

bool Translator::memory(const In& in) {
    switch (in.op) {
        case Op::ld_raw: { const Operand& t = in.operands.at(2); load_words(in, t, address(t, load1(in.operands[1], Num::U), nullptr, 0)); return true; }
        case Op::ld_structured: { const Operand& t = in.operands.at(3); load_words(in, t, address(t, load1(in.operands[1], Num::U), &in.operands[2], 0)); return true; }
        case Op::store_raw: { const Operand& t = in.operands.at(0); store_words(t, address(t, load1(in.operands.at(1), Num::U), nullptr, 0), in.operands.at(2)); return true; }
        case Op::store_structured: { const Operand& t = in.operands.at(0); store_words(t, address(t, load1(in.operands.at(1), Num::U), &in.operands.at(2), 0), in.operands.at(3)); return true; }
        case Op::ld_uav_typed: {
            const Operand& t = in.operands.at(2);
            const Resource& r = resource(t);
            const Num n = number(r.ret);
            const Id v = m_.op_id(OpImageRead, vec(n, 4), {m_.op_id(OpLoad, r.type, {r.var}), load(in.operands[1], (1u << shape(r.dim).coords) - 1, Num::I)});
            store_vec4(in.operands[0], v, n, t.swizzle);
            return true;
        }
        case Op::store_uav_typed: {
            const Resource& r = resource(in.operands.at(0));
            const Num n = number(r.ret);
            m_.op(OpImageWrite, {m_.op_id(OpLoad, r.type, {r.var}), load(in.operands.at(1), (1u << shape(r.dim).coords) - 1, Num::I), load(in.operands.at(2), 15, n)});
            return true;
        }
        case Op::imm_atomic_alloc: case Op::imm_atomic_consume: {
            const bool alloc = in.op == Op::imm_atomic_alloc;
            const Id p = m_.op_id(OpAccessChain, m_.t_ptr(Uniform, m_.t_uint()), {resource(in.operands.at(1)).counter_var, m_.u32(0), m_.u32(0)});
            Id v = m_.op_id(alloc ? OpAtomicIAdd : OpAtomicISub, m_.t_uint(), {p, m_.u32(1), m_.u32(0), m_.u32(1)});
            if (!alloc) v = m_.op_id(OpISub, m_.t_uint(), {v, m_.u32(1)});   // consume returns the value after the decrement
            store(in.operands[0], v, Num::U);
            return true;
        }
        case Op::sync: barrier(in.token >> 11 & 15); return true;
        default:
            if (in.op >= Op::atomic_and && in.op <= Op::imm_atomic_umin) { atomic(in); return true; }
            return false;
    }
}

}  // namespace nue::d3d11x
