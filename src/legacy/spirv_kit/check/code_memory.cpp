// Pointers, what they point to, and who may write there.
#include "check/code.hpp"

namespace nue::legacy::spirv::detail {

const Type& CodeCheck::pointee(uint32_t n) const {
    const Type& t = type(n);
    if (t.kind != Kind::Pointer) wrong_operand(n, "a pointer");
    return p_.type(t.element);
}

void CodeCheck::writable(uint32_t n) const {
    const Variable* v = p_.variable(id(n));
    if (read_only_.contains(id(n)) || (v && v->read_only)) wrong("writes to " + p_.show(id(n)) + ", which can only be read");
}

void CodeCheck::access_chain() {
    const Instruction& in = *in_;
    const Type& r = p_.type(in.type);
    pointee(1);
    const Type& base = type(1);
    if (r.kind != Kind::Pointer || r.storage != base.storage) wrong("its result is a " + p_.describe(in.type) + ", its base a " + p_.describe(base.id));
    const Variable* v = p_.variable(id(1));
    bool read_only = read_only_.contains(id(1)) || (v && v->read_only);
    Id at = base.element;
    for (uint32_t n = 2; n <= in.args.size(); ++n) {
        const Type& t = p_.type(at);
        numeric(n, Kind::Int, 1);
        const bool constant = p_.is(id(n), What::Constant);
        const uint32_t index = constant ? p_.constant_word(id(n)) : 0;
        const auto outside = [&] { wrong("index " + std::to_string(int32_t(index)) + " into a " + p_.describe(at)); };
        switch (t.kind) {
            case Kind::Struct:
                if (!constant) wrong("operand " + std::to_string(n) + " (" + p_.show(id(n)) + ") chooses a member of a struct and is no constant");
                if (index >= t.members.size()) outside();
                read_only |= t.member_decorations[index].non_writable;
                at = t.members[index];
                break;
            case Kind::Vector: case Kind::Matrix:
                if (constant && index >= t.count) outside();
                at = t.element;
                break;
            case Kind::Array: case Kind::RuntimeArray: at = t.element; break;    // too large an index is the machine's to find: the block may never run
            default: wrong("operand " + std::to_string(n) + " goes into a " + p_.describe(at));
        }
    }
    if (at != r.element) wrong("its result is a " + p_.describe(in.type) + ", and there is a " + p_.describe(at));
    if (read_only) read_only_.insert(in.result);
}

bool CodeCheck::memory() {
    const Instruction& in = *in_;
    switch (in.op) {
        case OpVariable: {
            const Type& t = p_.type(in.type);
            if (t.kind != Kind::Pointer || t.storage != Function || in.args[0] != Function) wrong("inside a function its storage class is Function");
            if (const Type& held = p_.type(t.element); held.opaque || held.endless) wrong("it holds a " + p_.describe(t.element));
            if (in.args.size() > 1) {
                if (!p_.is(id(2), What::Constant)) wrong("its initial value " + p_.show(id(2)) + " is no constant");
                exactly(2, t.element);
            }
            return true;
        }
        case OpLoad: {
            const Type& held = pointee(1);
            if (held.id != in.type) wrong("its result is a " + p_.describe(in.type) + ", and there is a " + p_.describe(held.id));
            if (held.endless || (held.opaque && !is_opaque(held))) wrong("a " + p_.describe(held.id) + " cannot be loaded as a whole");
            return true;
        }
        case OpStore:
            if (pointee(1).opaque || pointee(1).endless) wrong_operand(1, "a pointer to something that can be stored");
            exactly(2, pointee(1).id);
            writable(1);
            return true;
        case OpCopyMemory:
            if (pointee(1).id != pointee(2).id) wrong_operand(2, "a pointer to a " + p_.describe(pointee(1).id));
            if (pointee(1).opaque || pointee(1).endless) wrong_operand(1, "a pointer to something that can be stored");
            writable(1);
            return true;
        case OpAccessChain: case OpInBoundsAccessChain: access_chain(); return true;
        case OpArrayLength: {
            const Type& t = pointee(1);
            if (t.kind != Kind::Struct || t.members.empty() || p_.type(t.members.back()).kind != Kind::RuntimeArray) wrong_operand(1, "a pointer to a struct that ends in an array without a length");
            if (in.args[1] + 1 != t.members.size()) wrong("member " + std::to_string(in.args[1]) + " is not the last one");
            const Type& storage = type(1);
            if (storage.storage != Uniform && storage.storage != StorageBuffer) wrong_operand(1, "a storage buffer");
            if (const Numbers r = result(Kind::Int); r.count != 1 || r.is_signed) wrong("its result is a " + p_.describe(in.type));
            return true;
        }
        case OpImageTexelPointer:
            if (p_.type(in.type).kind != Kind::Pointer || p_.type(in.type).storage != Image) wrong("its result is a " + p_.describe(in.type));
            if (pointee(1).kind != Kind::Image) wrong_operand(1, "a pointer to an image");
            return true;
        default: return atomic();
    }
}

bool CodeCheck::atomic() {
    const Instruction& in = *in_;
    if (in.op < OpAtomicLoad || in.op > OpAtomicXor) return false;
    const Type& held = pointee(1);
    if (held.kind != Kind::Int) wrong_operand(1, "a pointer to an integer");
    const uint32_t storage = type(1).storage;
    if (storage != Uniform && storage != StorageBuffer && storage != Workgroup && storage != Image) wrong_operand(1, "a pointer into a storage buffer, shared memory or an image");
    constant_number(2);                                       // scope
    constant_number(3);                                       // semantics
    if (in.op != OpAtomicLoad) writable(1);
    if (in.op != OpAtomicStore && in.type != held.id) wrong("its result is a " + p_.describe(in.type) + ", and there is a " + p_.describe(held.id));
    if (in.op == OpAtomicCompareExchange) { constant_number(4); exactly(5, held.id); exactly(6, held.id); }
    else if (in.op != OpAtomicLoad && in.op != OpAtomicIIncrement && in.op != OpAtomicIDecrement) exactly(4, held.id);
    return true;
}

}  // namespace nue::legacy::spirv::detail
