// The guest of test_vfpu: every instruction of the PSP's vector unit that calculates, as a function of its own, with prefixes that are known and prefixes that are not. vfpu_forms.hpp says what such a function does.
#include "vfpu_forms.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;
using namespace vfpu_guest;
namespace unit = nue::legacy::mips::test::vfpu;

static void load(Assembler& a, unsigned matrix, uint32_t from) { for (unsigned k = 0; k < 4; ++k) unit::lv_q(a, unit::C(matrix, k), int32_t(from + 16 * k), a0); }

// What an instruction left, as the run's result: the matrix, the conditions, the prefix registers
static void store(Assembler& a, unsigned matrix, unsigned run) {
    const int32_t to = int32_t(kResults + run * kResultSize);
    for (unsigned k = 0; k < 4; ++k) unit::sv_q(a, unit::C(matrix, k), to + int32_t(16 * k), a0);
    unit::mfvc(a, t0, 3);
    a.sw(t0, to + int32_t(kAfterConditions), a0);
    for (unsigned k = 0; k < 3; ++k) {
        unit::mfvc(a, t0, k);
        a.sw(t0, to + int32_t(kAfterPrefixes + 4 * k), a0);
    }
}
static void between_runs(Assembler& a) {
    unit::mtvc(a, t1, 3);
    unit::vzero(a, 1, unit::S(7, 0, 0));
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    for (const Form& f : forms()) {
        a.function(f.function());
        load(a, 0, kD);
        load(a, 1, kS);
        load(a, 2, kT);
        a.lw(t1, int32_t(kConditions), a0);
        unit::mtvc(a, t1, 3);
        for (unsigned k = 0; k < 3; ++k) {
            a.lw(t0, int32_t(kPrefixes + 4 * k), a0);
            unit::mtvc(a, t0, k);
        }
        f.append(a, 0, 4, 8);
        store(a, 0, 0);
        if (f.first) {
            for (unsigned run = 1; run < 4; ++run) {
                load(a, 0, kD);
                between_runs(a);
                unit::vpfxs(a, kFolded[run - 1].s);
                unit::vpfxt(a, kFolded[run - 1].t);
                unit::vpfxd(a, kFolded[run - 1].d);
                f.append(a, 0, 4, 8);
                store(a, 0, run);
            }
            between_runs(a);
            f.append(a, 0x24, 0x24, 0x28);
            store(a, 1, 4);
        }
        a.jr(ra);
        a.nop();
    }
    return write_guest(argv[1], "vfpu", a.program(Profile::allegrex, "vfpu"), "prefix = \"vfpu_\"\nfiles = 8");
}
