// Assembles the guests of the floating point tests in one folder: fpu_programs, functions that are more than one instruction (test_fpu.cpp says what each has to do), and fpu_rows, every instruction by itself (fpu_cases.hpp).
#include "fpu_cases.hpp"
#include "fpu_memory.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

namespace {

constexpr uint32_t kConsole = 0x00040001u;                       // FPSCR as the console starts

struct Writer : Assembler {
    Writer() : Assembler(kFpuProgram, Profile::sh4) {}
    Label begin(const char* name) { pool(); const Label l = bound(); function(name); return l; }
    void fpscr(uint32_t value, Reg by) { literal(value, by); op(Op::lds_fpscr, 0, by); }
    void get(unsigned n, Reg m) { op(Op::fmov_load_inc, n, m); }                                                        // fmov.s @Rm+,FRn
    void put(unsigned m, Reg n) { op(Op::fmov_store_dec, n, m); }                                                       // fmov.s FRm,@-Rn
    void number(Reg m, unsigned n) { op(Op::lds_fpul, 0, m); op(Op::float_, n); }                                       // FRn or DRn = the whole number in Rm
    void leave() { rts(); nop(); }
};

void arithmetic(Writer& a) {
    a.begin("quotient");                                         // fr0 = r5 / r4, both whole numbers, in the mode it is entered with
    a.number(r4, 2); a.number(r5, 0);
    a.rts(); a.op(Op::fdiv, 0, 2);
    a.begin("quotient_in");                                      // the same with FPSCR = r6 while it divides: the program changes the rounding by itself
    a.op(Op::sts_l_fpscr, r15);
    a.op(Op::lds_fpscr, 0, r6);
    a.number(r4, 2); a.number(r5, 0); a.op(Op::fdiv, 0, 2);
    a.op(Op::lds_l_fpscr, 0, r15);
    a.leave();
    a.begin("compare");                                          // r0 = fr0 == fr1, r1 = fr0 > fr1, r2 = fr1 > fr0
    a.op(Op::fcmp_eq, 0, 1); a.op(Op::movt, r0); a.op(Op::fcmp_gt, 0, 1); a.op(Op::movt, r1); a.op(Op::fcmp_gt, 1, 0);
    a.rts(); a.op(Op::movt, r2);
    // dr0 = the mean of two singles at r4, computed with doubles, the way compilers do it: PR is changed in a register, and changed back.
    const auto middle = a.begin("middle");
    a.get(1, r4); a.get(3, r4);
    a.op(Op::sts_fpscr, r1); a.mov(8, r2); a.op(Op::shll16, r2); a.op(Op::xor_, r1, r2); a.op(Op::lds_fpscr, 0, r1);
    a.op(Op::flds, 0, 1); a.op(Op::fcnvsd, 2); a.op(Op::flds, 0, 3); a.op(Op::fcnvsd, 0);                               // fields of fcnvsd are pairs: dr4, dr0
    a.op(Op::fadd, 0, 4);
    a.mov(2, r3); a.number(r3, 2); a.op(Op::fdiv, 0, 2);
    a.op(Op::xor_, r1, r2); a.op(Op::lds_fpscr, 0, r1);
    a.leave();
    a.begin("middle_from_start");                                // through this one the tool knows the mode in `middle` as well
    a.push_pr(); a.fpscr(kConsole, r0); a.literal(middle, r3); a.jsr(r3); a.nop(); a.pop_pr();
    a.leave();
}

void moves(Writer& a) {
    const auto toggles = a.begin("toggles");
    a.rts(); a.op(Op::fschg);
    const auto body = [&] {                                      // from r4: into fr4 or dr4 behind a call that changes SZ, into fr8 or dr8 behind another one
        a.bsr(toggles); a.nop(); a.get(4, r4);
        a.bsr(toggles); a.nop(); a.get(8, r4);
    };
    a.begin("mixed");
    a.push_pr(); body(); a.pop_pr(); a.leave();
    a.begin("mixed_from_start");                                 // the same where the tool knows
    a.push_pr(); a.fpscr(kConsole, r1); body(); a.pop_pr(); a.leave();
    a.begin("spill");                                            // keeps fr12 to fr15 on the stack, in the size that it was entered with, while it uses them
    a.put(14, r15); a.put(12, r15); a.push_pr();
    a.bsr(toggles); a.nop();
    a.op(Op::fldi0, 12); a.op(Op::fldi1, 14);
    a.bsr(toggles); a.nop();
    a.pop_pr(); a.get(12, r15); a.get(14, r15);
    a.leave();
    a.begin("pairs");                                            // through both banks, and backwards into memory below r5
    a.fpscr(kConsole | kFpscrSz, r1);
    a.get(4, r4); a.get(5, r4);                                  // dr4, xd4
    a.op(Op::fmov_reg, 9, 4); a.op(Op::fmov_reg, 8, 5);          // xd8 = dr4, dr8 = xd4
    a.put(9, r5); a.put(8, r5);
    a.op(Op::fmov_reg, 10, 8); a.op(Op::fmov_reg, 11, 9);        // dr10 = dr8, xd10 = xd8
    a.leave();
    a.begin("other_bank");                                       // fr3 = 1 in the other bank, which `lds` brings and `lds.l` takes away again
    a.op(Op::sts_l_fpscr, r15);
    a.op(Op::sts_fpscr, r1); a.literal(kFpscrFr, r2); a.op(Op::xor_, r1, r2); a.op(Op::lds_fpscr, 0, r1);
    a.op(Op::fldi1, 3);
    a.op(Op::lds_l_fpscr, 0, r15);
    a.leave();
    a.begin("queue");                                            // the store queues, whose address the tool sees
    a.literal(0xE0000008u, r1); a.op(Op::fmov_store, r1, 4);
    a.literal(0xE0000030u, r2); a.op(Op::fmov_store_dec, r2, 6);
    a.op(Op::fmov_load, 8, r1);
    a.leave();
}

void vectors(Writer& a) {
    a.begin("load_matrix");                                      // sixteen singles at r4 into the bank that ftrv reads
    a.op(Op::frchg);
    for (unsigned n = 0; n < 16; ++n) a.get(n, r4);
    a.rts(); a.op(Op::frchg);
    const auto in_pairs = a.begin("load_matrix_pairs");
    a.op(Op::fschg);
    for (unsigned n = 0; n < 16; n += 2) a.get(n + 1, r4);       // xd0, xd2 ...
    a.rts(); a.op(Op::fschg);
    a.begin("transform");                                        // r7 vectors at r5 by the matrix at r4, to r6
    a.push_pr(); a.fpscr(kConsole, r1); a.bsr(in_pairs); a.nop();
    const auto loop = a.bound();
    for (unsigned n = 0; n < 4; ++n) a.get(n, r5);
    a.op(Op::ftrv, 0);
    a.add(16, r6);
    for (unsigned n = 4; n-- > 0;) a.put(n, r6);
    a.dt(r7); a.bf_s(loop); a.add(16, r6);
    a.pop_pr(); a.leave();
    a.begin("inner_product");                                    // fr3 = fv0 . fv4
    a.rts(); a.op(Op::fipr, 0, 1);
    a.begin("wave");                                             // fr2 = the sine and fr3 = the cosine of r4, fr0 = 1 / sqrt(fr0)
    a.op(Op::lds_fpul, 0, r4); a.op(Op::fsca, 1);
    a.rts(); a.op(Op::fsrra, 0);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = argv[1], header = "runtime_header = \"fpu_memory.hpp\"\n";
    Writer a;
    a.begin("start");                                            // the entry point. Nobody calls it
    a.fpscr(kConsole, r0); a.leave();
    arithmetic(a);
    moves(a);
    vectors(a);
    if (!write_guest(folder, "fpu_programs", a.program("fpu_programs"), header + "prefix = \"fpu_\"\n")) return 1;
    if (!write_guest(folder, "fpu_fast", a.program("fpu_fast"), header + "prefix = \"fast_\"\n")) return 1;
    if (!write_guest(folder, "fpu_rows", fpu_cases_program(kFpuProgram, "fpu_rows"), header + "prefix = \"rows_\"\nfiles = 4\n")) return 1;
    return 0;
}
