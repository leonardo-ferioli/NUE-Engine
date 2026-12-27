// The sums, products, maxima and minima of vector unit 0 that the maker of the guest (make_ee_float_vu0.cpp) and the tests share: a list made from the order of the two tables.
//
// The functions of the guest, for an operation `op`. vf3 is the destination, vf1 and vf2 the operands:
//   op_<dest>         op.<dest> $vf3, $vf1, $vf2         for each of kDests. The accumulator's: op.<dest> $ACC, $vf1, $vf2
//   op_to_first       op.xyzw $vf1, $vf1, $vf2           not for the accumulator's, like the next two
//   op_to_second      op.xyzw $vf2, $vf1, $vf2
//   op_to_zero        op.xyzw $vf0, $vf1, $vf2           leaves its flags and nothing else
//   op_unseen         op.xyz as above, then vsub.w $vf4, $vf0, $vf0, which replaces the flags before anybody can read them
#pragma once

#include "mips/asm/vu0.hpp"

namespace nue::legacy::mips::test {

struct VectorOperation {
    std::string name;
    unsigned index;                                              // in its table
    bool to_acc;                                                 // the second table
    char symbol;                                                 // + - * for sums and products, a for acc + product, s for acc - product, > maximum, < minimum, o for the two halves of the cross product
    char operand;                                                // x y z w: that lane of vf2; q, i: the register; v: the vector
    bool flags() const { return symbol != '>' && symbol != '<'; }
    void append(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) const {
        const unsigned second = operand == 'q' || operand == 'i' ? 0 : ft;
        if (to_acc) vu0::second(a, index, dest, fs, second);
        else vu0::first(a, index, dest, fd, fs, second);
    }
};

struct DestName { const char* name; unsigned dest; };
inline constexpr DestName kDests[] = {{"xyzw", vu0::xyzw}, {"xz", vu0::xz}, {"w", vu0::w}};

inline std::vector<VectorOperation> vector_operations() {
    struct Family { const char* name; char symbol; unsigned lanes, q, i, vector; bool both; };
    constexpr unsigned no = 0xFF;
    static constexpr Family families[] = {
        {"vadd", '+', 0x00, 0x20, 0x22, 0x28, true}, {"vsub", '-', 0x04, 0x24, 0x26, 0x2C, true}, {"vmadd", 'a', 0x08, 0x21, 0x23, 0x29, true}, {"vmsub", 's', 0x0C, 0x25, 0x27, 0x2D, true},
        {"vmul", '*', 0x18, 0x1C, 0x1E, 0x2A, true}, {"vmax", '>', 0x10, no, 0x1D, 0x2B, false}, {"vmini", '<', 0x14, no, 0x1F, 0x2F, false},
    };
    std::vector<VectorOperation> list;
    for (const bool to_acc : {false, true}) {
        for (const Family& f : families) {
            if (to_acc && !f.both) continue;
            const std::string name = std::string(f.name) + (to_acc ? "a" : "");
            for (unsigned lane = 0; lane < 4; ++lane) list.push_back({name + "xyzw"[lane], f.lanes + lane, to_acc, f.symbol, "xyzw"[lane]});
            if (f.q != no) list.push_back({name + "q", f.q, to_acc, f.symbol, 'q'});
            list.push_back({name + "i", f.i, to_acc, f.symbol, 'i'});
            list.push_back({name, f.vector, to_acc, f.symbol, 'v'});
        }
        list.push_back({to_acc ? "vopmula" : "vopmsub", 0x2E, to_acc, 'o', 'v'});
    }
    return list;
}

// One operand, lane by lane, without flags: a function `<name>_<dest>` that writes vf3 from vf1, and `<name>_to_itself`
struct LaneOperation { const char* name; void (*append)(Assembler& a, unsigned dest, unsigned ft, unsigned fs); };
inline constexpr LaneOperation kLaneOperations[] = {
    {"vitof0", vu0::vitof0}, {"vitof4", vu0::vitof4}, {"vitof12", vu0::vitof12}, {"vitof15", vu0::vitof15}, {"vftoi0", vu0::vftoi0}, {"vftoi4", vu0::vftoi4}, {"vftoi12", vu0::vftoi12},
    {"vftoi15", vu0::vftoi15}, {"vabs", vu0::vabs}, {"vmove", vu0::vmove}, {"vmr32", vu0::vmr32},
};

}  // namespace nue::legacy::mips::test
