// The registers that each instruction reads and writes, as the recompiler's decoder names them and as the interpreter uses them (registers.hpp).
#include "registers.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

TEST_CASE(r3000a) { compare_registers<R3000Context>(Profile::r3000a); }
TEST_CASE(iop) { compare_registers<R3000Context>(Profile::iop); }
TEST_CASE(vr4300) { compare_registers<Vr4300Context, true>(Profile::vr4300); }
TEST_CASE(r5900) { compare_registers<R5900Context>(Profile::r5900); }
TEST_CASE(allegrex) { compare_registers<AllegrexContext>(Profile::allegrex); }

TEST_MAIN_BEGIN
RUN(r3000a);
RUN(iop);
RUN(vr4300);
RUN(r5900);
RUN(allegrex);
TEST_MAIN_END
