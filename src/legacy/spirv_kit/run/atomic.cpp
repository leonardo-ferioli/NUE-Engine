// Atomic operations on integers in storage buffers and shared memory. One invocation runs alone, so each is a load and a store. Those on images need a pointer to a
// texel, which the machine does not know (OpImageTexelPointer).
#include "run/machine.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {

bool Machine::atomic(const Instruction& in) {
    if (in.op < OpAtomicLoad || in.op > OpAtomicXor) return false;
    const uint32_t* pointer = arg(in, 1);
    const Id type = p_.type_of(in.args[0]).element;
    if (in.op == OpAtomicStore) { write(in, pointer, type, arg(in, 4)); return true; }
    uint32_t was = 0;
    read(in, pointer, type, &was);
    const auto put = [&](uint32_t v) { write(in, pointer, type, &v); };
    const auto operand = [&] { return *arg(in, 4); };
    const auto is_less = [&](uint32_t a, uint32_t b) { return int32_t(a) < int32_t(b); };
    switch (in.op) {
        case OpAtomicLoad: break;
        case OpAtomicExchange: put(operand()); break;
        case OpAtomicCompareExchange: if (was == *arg(in, 6)) put(*arg(in, 5)); break;
        case OpAtomicIIncrement: put(was + 1); break;
        case OpAtomicIDecrement: put(was - 1); break;
        case OpAtomicIAdd: put(was + operand()); break;
        case OpAtomicISub: put(was - operand()); break;
        case OpAtomicSMin: put(is_less(operand(), was) ? operand() : was); break;
        case OpAtomicUMin: put(std::min(was, operand())); break;
        case OpAtomicSMax: put(is_less(was, operand()) ? operand() : was); break;
        case OpAtomicUMax: put(std::max(was, operand())); break;
        case OpAtomicAnd: put(was & operand()); break;
        case OpAtomicOr: put(was | operand()); break;
        case OpAtomicXor: put(was ^ operand()); break;
        default: return false;
    }
    *out(in) = was;
    return true;
}

}  // namespace nue::legacy::spirv::detail
