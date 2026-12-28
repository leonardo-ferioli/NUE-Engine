// The R3000A, the PlayStation 2's I/O processor and the VR4300: the interpreter carries out exactly the instructions that the recompiler translates (coverage.hpp).
#include "coverage.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

TEST_CASE(r3000a) { compare_coverage<R3000Context>(Profile::r3000a); }
TEST_CASE(iop) { compare_coverage<R3000Context>(Profile::iop); }
TEST_CASE(vr4300) { compare_coverage<Vr4300Context, true>(Profile::vr4300); }

TEST_MAIN_BEGIN
RUN(r3000a);
RUN(iop);
RUN(vr4300);
TEST_MAIN_END
