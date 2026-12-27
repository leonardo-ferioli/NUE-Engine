// The floating point programs of legacy_sh (make_fpu.cpp), interpreted: rounding that a program changes, functions entered in every mode, both banks, matrices, store queues. The tests are those of generated code, test_fpu.cpp, with
// the interpreter in the place of the guest's translation. The second guest in them stays translated: it is the form of ftrv and fipr that is not exact, which the interpreter does not have.
#include "fpu_programs.h"

#define INTERPRETED_BEGIN ::nue::legacy::sh::test::kFpuProgram
#define INTERPRETED_END (::nue::legacy::sh::test::kFpuRam + ::nue::legacy::sh::test::kFpuRamBytes)
#include "interp_program.hpp"

#define fpu_module kInterpretedModule
#include "../test_fpu.cpp"
