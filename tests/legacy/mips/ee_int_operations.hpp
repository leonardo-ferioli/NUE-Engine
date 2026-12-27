// The list of instructions that the maker of the guest (make_ee_int.cpp) and the tests share: name, what kind of operands it has, and how it is assembled.
//
// The functions of the guest, for an operation `op`. v0 is the result, a0 and a1 the operands in the order that assemblers write them:
//   op                  op v0, a0, a1
//   op_to_first         op a0, a0, a1     in the delay slot of the return
//   op_to_second        op a1, a0, a1
//   op_to_zero          op $0, a0, a1
//   op_first_zero       op v0, $0, a1
//   op_second_zero      op v0, a0, $0
//   op_by_<n>           op v0, a0, n      the shifts by an amount in the instruction, n from 0 to 31
#pragma once

#include "mips/asm/r5900.hpp"

namespace nue::legacy::mips::test {

enum class Form : uint8_t {
    two,                                                         // rd, two operands
    one,                                                         // rd, one operand
    amount,                                                      // rd, one operand, a number in the instruction
    divide,                                                      // two operands, results in HI and LO only
    from,                                                        // rd, from HI and LO
    to                                                           // one operand, to HI and LO
};
struct Operation {
    const char* name;
    Form form;
    bool whole;                                                  // the result has 128 bits. Otherwise the upper half of rd stays as it was
    void (*append)(Assembler& a, Reg d, Reg x, Reg y, unsigned n);
};

#define NUE_TWO(name, whole) {#name, Form::two, whole, [](Assembler& a, Reg d, Reg x, Reg y, unsigned) { ee::name(a, d, x, y); }}
#define NUE_ONE(name, whole) {#name, Form::one, whole, [](Assembler& a, Reg d, Reg x, Reg, unsigned) { ee::name(a, d, x); }}
#define NUE_AMOUNT(name) {#name, Form::amount, true, [](Assembler& a, Reg d, Reg x, Reg, unsigned n) { ee::name(a, d, x, n); }}
#define NUE_DIVIDE(name) {#name, Form::divide, false, [](Assembler& a, Reg, Reg x, Reg y, unsigned) { ee::name(a, x, y); }}
#define NUE_FROM(name, whole) {#name, Form::from, whole, [](Assembler& a, Reg d, Reg, Reg, unsigned) { ee::name(a, d); }}
#define NUE_TO(name) {#name, Form::to, false, [](Assembler& a, Reg, Reg x, Reg, unsigned) { ee::name(a, x); }}
inline constexpr Operation kOperations[] = {
    NUE_TWO(paddb, true), NUE_TWO(paddh, true), NUE_TWO(paddw, true), NUE_TWO(psubb, true), NUE_TWO(psubh, true), NUE_TWO(psubw, true),
    NUE_TWO(paddsb, true), NUE_TWO(paddsh, true), NUE_TWO(paddsw, true), NUE_TWO(psubsb, true), NUE_TWO(psubsh, true), NUE_TWO(psubsw, true),
    NUE_TWO(paddub, true), NUE_TWO(padduh, true), NUE_TWO(padduw, true), NUE_TWO(psubub, true), NUE_TWO(psubuh, true), NUE_TWO(psubuw, true), NUE_TWO(padsbh, true),
    NUE_TWO(pcgtb, true), NUE_TWO(pcgth, true), NUE_TWO(pcgtw, true), NUE_TWO(pceqb, true), NUE_TWO(pceqh, true), NUE_TWO(pceqw, true),
    NUE_TWO(pmaxh, true), NUE_TWO(pmaxw, true), NUE_TWO(pminh, true), NUE_TWO(pminw, true), NUE_ONE(pabsh, true), NUE_ONE(pabsw, true),
    NUE_TWO(pand, true), NUE_TWO(por, true), NUE_TWO(pxor, true), NUE_TWO(pnor, true),
    NUE_AMOUNT(psllh), NUE_AMOUNT(psrlh), NUE_AMOUNT(psrah), NUE_AMOUNT(psllw), NUE_AMOUNT(psrlw), NUE_AMOUNT(psraw),
    NUE_TWO(psllvw, true), NUE_TWO(psrlvw, true), NUE_TWO(psravw, true),
    NUE_TWO(pextlb, true), NUE_TWO(pextlh, true), NUE_TWO(pextlw, true), NUE_TWO(pextub, true), NUE_TWO(pextuh, true), NUE_TWO(pextuw, true),
    NUE_TWO(ppacb, true), NUE_TWO(ppach, true), NUE_TWO(ppacw, true), NUE_TWO(pcpyld, true), NUE_TWO(pcpyud, true), NUE_TWO(pinth, true), NUE_TWO(pinteh, true),
    NUE_ONE(pcpyh, true), NUE_ONE(pexeh, true), NUE_ONE(pexch, true), NUE_ONE(prevh, true), NUE_ONE(pexew, true), NUE_ONE(pexcw, true), NUE_ONE(prot3w, true), NUE_ONE(pext5, true), NUE_ONE(ppac5, true),
    NUE_TWO(pmultw, true), NUE_TWO(pmultuw, true), NUE_TWO(pmaddw, true), NUE_TWO(pmadduw, true), NUE_TWO(pmsubw, true),
    NUE_TWO(pmulth, true), NUE_TWO(pmaddh, true), NUE_TWO(pmsubh, true), NUE_TWO(phmadh, true), NUE_TWO(phmsbh, true),
    NUE_DIVIDE(pdivw), NUE_DIVIDE(pdivuw), NUE_DIVIDE(pdivbw),
    NUE_FROM(pmfhi, true), NUE_FROM(pmflo, true), NUE_FROM(pmfhl_lw, true), NUE_FROM(pmfhl_uw, true), NUE_FROM(pmfhl_slw, true), NUE_FROM(pmfhl_lh, true), NUE_FROM(pmfhl_sh, true),
    NUE_TO(pmthi), NUE_TO(pmtlo), NUE_TO(pmthl_lw),
    // the scalar ones: 64 bits of rd, and one half of HI and LO
    NUE_TWO(mult, false), NUE_TWO(multu, false), NUE_TWO(madd, false), NUE_TWO(maddu, false), NUE_TWO(mult1, false), NUE_TWO(multu1, false), NUE_TWO(madd1, false), NUE_TWO(maddu1, false),
    NUE_DIVIDE(div1), NUE_DIVIDE(divu1), NUE_FROM(mfhi1, false), NUE_FROM(mflo1, false), NUE_TO(mthi1), NUE_TO(mtlo1), NUE_ONE(plzcw, false),
    // what every MIPS has for the first pair (emit/muldiv.cpp): the console's records have them side by side with the second one
    {"div", Form::divide, false, [](Assembler& a, Reg, Reg x, Reg y, unsigned) { a.div(x, y); }},
    {"divu", Form::divide, false, [](Assembler& a, Reg, Reg x, Reg y, unsigned) { a.divu(x, y); }},
    {"mfhi", Form::from, false, [](Assembler& a, Reg d, Reg, Reg, unsigned) { a.mfhi(d); }},
    {"mflo", Form::from, false, [](Assembler& a, Reg d, Reg, Reg, unsigned) { a.mflo(d); }},
    {"mthi", Form::to, false, [](Assembler& a, Reg, Reg x, Reg, unsigned) { a.mthi(x); }},
    {"mtlo", Form::to, false, [](Assembler& a, Reg, Reg x, Reg, unsigned) { a.mtlo(x); }},
};
#undef NUE_TWO
#undef NUE_ONE
#undef NUE_AMOUNT
#undef NUE_DIVIDE
#undef NUE_FROM
#undef NUE_TO

}  // namespace nue::legacy::mips::test
