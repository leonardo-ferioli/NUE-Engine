// The Emotion Engine: the interpreter carries out exactly the instructions that the recompiler translates (coverage.hpp).
#include "coverage.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

TEST_CASE(r5900) { compare_coverage<R5900Context>(Profile::r5900); }

TEST_MAIN_BEGIN
RUN(r5900);
TEST_MAIN_END
