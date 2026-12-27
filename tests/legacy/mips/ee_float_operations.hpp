// The instructions of coprocessor 1 that the maker of the guest (make_ee_float.cpp) and the tests share: name, what operands it has, how it is assembled.
//
// The functions of the guest, for an operation `op`:
//   op                op.s $f0, $f1, $f2       with one operand $f0, $f1 (sqrt.s: $f0, $f2); without a result $f1, $f2
//   op_to_first       op.s $f1, $f1, $f2       in the delay slot of the return
//   op_to_second      op.s $f2, $f1, $f2
#pragma once

#include "mips/asm/vu0.hpp"

namespace nue::legacy::mips::test {

enum class FloatForm : uint8_t {
    two,                                                         // fd, two operands
    one,                                                         // fd, fs
    root,                                                        // fd, ft
    acc,                                                         // two operands, to the accumulator
    compare                                                      // two operands, to the condition
};
struct FloatOperation {
    const char* name;
    FloatForm form;
    bool adds;                                                   // the accumulator is an operand too
    void (*append)(Assembler& a, unsigned fd, unsigned fs, unsigned ft);
};

#define NUE_TWO(name, adds) {#name, FloatForm::two, adds, [](Assembler& a, unsigned fd, unsigned fs, unsigned ft) { cop1::name(a, fd, fs, ft); }}
#define NUE_ONE(name) {#name, FloatForm::one, false, [](Assembler& a, unsigned fd, unsigned fs, unsigned) { cop1::name(a, fd, fs); }}
#define NUE_ACC(name, adds) {#name, FloatForm::acc, adds, [](Assembler& a, unsigned, unsigned fs, unsigned ft) { cop1::name(a, fs, ft); }}
#define NUE_COMPARE(name) {#name, FloatForm::compare, false, [](Assembler& a, unsigned, unsigned fs, unsigned ft) { cop1::name(a, fs, ft); }}
inline constexpr FloatOperation kFloatOperations[] = {
    NUE_TWO(add_s, false), NUE_TWO(sub_s, false), NUE_TWO(mul_s, false), NUE_TWO(div_s, false), NUE_TWO(rsqrt_s, false), NUE_TWO(max_s, false), NUE_TWO(min_s, false), NUE_TWO(madd_s, true), NUE_TWO(msub_s, true),
    NUE_ONE(abs_s), NUE_ONE(mov_s), NUE_ONE(neg_s), NUE_ONE(cvt_w_s), NUE_ONE(cvt_s_w),
    {"sqrt_s", FloatForm::root, false, [](Assembler& a, unsigned fd, unsigned, unsigned ft) { cop1::sqrt_s(a, fd, ft); }},
    NUE_ACC(adda_s, false), NUE_ACC(suba_s, false), NUE_ACC(mula_s, false), NUE_ACC(madda_s, true), NUE_ACC(msuba_s, true),
    NUE_COMPARE(c_f_s), NUE_COMPARE(c_eq_s), NUE_COMPARE(c_lt_s), NUE_COMPARE(c_le_s),
};
#undef NUE_TWO
#undef NUE_ONE
#undef NUE_ACC
#undef NUE_COMPARE

}  // namespace nue::legacy::mips::test
