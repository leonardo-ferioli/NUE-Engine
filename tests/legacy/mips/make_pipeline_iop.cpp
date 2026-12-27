// The guest of test_pipeline_iop: the same functions for the PlayStation 2's I/O processor, whose answers are on record (ps2autotests, cpu/iop). Checked returns, no checkpoints, flat memory, no prefix: the names of
// the functions meet the host's C library.
#include "mips/pipeline_parts.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    basics(a);
    delay_slots(a);
    recorded_delay_slots(a, false);
    load_delays(a);
    division(a, true);
    unaligned(a, false);
    long_jump(a);
    calls_to_the_host(a);
    // void* memcpy(void* to, const void* from, unsigned n), byte by byte: called like the host's own, and it must not become it
    {
        auto loop = a.label(), end = a.label();
        a.function("memcpy");
        a.move(v0, a0);
        a.beq(a2, zero, end);
        a.nop();
        a.bind(loop);
        a.lbu(t0, 0, a1);
        a.addiu(a1, a1, 1);
        a.sb(t0, 0, a0);
        a.addiu(a2, a2, -1);
        a.bne(a2, zero, loop);
        a.addiu(a0, a0, 1);
        a.bind(end);
        a.jr(ra);
        a.nop();
    }
    // The register banks of coprocessor 0 and the exception's end, as a module's interrupt code uses them
    a.function("main");
    a.mfc0(v0, 15);
    a.jr(ra);
    a.nop();
    return write_guest(argv[1], "pipeline_iop", a.program(Profile::iop, "pipeline_iop"), "checked_returns = true");
}
