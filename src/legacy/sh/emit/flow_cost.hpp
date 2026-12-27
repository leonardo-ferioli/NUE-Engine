// What an instruction costs, in cycles of its processor: one, and two for a product, which keeps the next one waiting. The numbers are the "issue" column of shared-ptr/sh_insns, which is the same for both processors in
// these rows; what memory, caches and the second pipeline of the SH-4 do to the time is not counted. A step of a division (`div1`) is an ordinary instruction.
// Generated code and an interpreter that is compared with it have to count alike: both ask here.
#pragma once

#include "isa/isa.hpp"

namespace nue::legacy::sh::recomp {

inline constexpr uint32_t cost_of(isa::Op op) {
    using isa::Op;
    switch (op) {
        case Op::mul_l: case Op::muls_w: case Op::mulu_w: case Op::dmuls_l: case Op::dmulu_l: case Op::mac_w: case Op::mac_l: return 2;
        default: return 1;
    }
}

}  // namespace nue::legacy::sh::recomp
