// The PSP's processor with its vector unit: the interpreter carries out exactly the instructions that the recompiler translates (coverage.hpp).
#include "coverage.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

TEST_CASE(allegrex) { compare_coverage<AllegrexContext>(Profile::allegrex); }

TEST_MAIN_BEGIN
RUN(allegrex);
TEST_MAIN_END
