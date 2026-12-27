// The 39 rows of the FPU, interpreted, in every mode, alone and in a slot: the tests of generated code, test_fpu_cases.cpp, with the interpreter in its place. What moves bits is compared with a second model, what computes with exact
// fractions that were rounded once.
#include "fpu_rows.h"

#define INTERPRETED_BEGIN ::nue::legacy::sh::test::kFpuProgram
#define INTERPRETED_END (::nue::legacy::sh::test::kFpuRam + ::nue::legacy::sh::test::kFpuRamBytes)
#include "interp_program.hpp"

#define rows_module kInterpretedModule
#include "../test_fpu_cases.cpp"
