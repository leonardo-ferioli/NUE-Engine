// Assembles the guests that only the tests of the interpreter have, all in one folder, for both processors:
//   interp_jumps_<p>      every jump with every kind of slot (single_jumps.hpp)
//   interp_chance_<p>     programs put together by chance (interp_chance.hpp)
//   interp_fpu            every instruction of the FPU, as in the guest fpu_rows of legacy_sh (fpu_cases.hpp), translated with its time counted
#include "fpu_cases.hpp"
#include "fpu_memory.hpp"
#include "interp_chance.hpp"
#include "pipeline_memory.hpp"
#include "single_jumps.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = argv[1];
    for (const Profile p : {Profile::sh2, Profile::sh4}) {
        const std::string which = std::string("_") + profile_name(p);
        const std::string header = "runtime_header = \"pipeline_memory.hpp\"\ncheckpoints = true\nfiles = 2\n";
        if (!write_guest(folder, "interp_jumps" + which, jumps_program(p, program_of(p), "interp_jumps" + which), header + "prefix = \"jumps_\"\n")) return 1;
        // The SH-4 has the memory of the floating point tests, whose header lets generated code check what the tool found out about FPSCR.
        const bool sh4 = p == Profile::sh4;
        ChanceWriter chance(sh4 ? kFpuProgram : program_of(p), p, 0x5EED0001u + uint32_t(sh4));
        if (!write_guest(folder, "interp_chance" + which, chance.write("interp_chance" + which),
                         (sh4 ? "runtime_header = \"fpu_memory.hpp\"\ncheckpoints = true\nfiles = 2\n" : header) + "prefix = \"chance" + which + "_\"\n")) return 1;
    }
    if (!write_guest(folder, "interp_fpu", fpu_cases_program(kFpuProgram, "interp_fpu"), "runtime_header = \"fpu_memory.hpp\"\ncheckpoints = true\nfiles = 4\nprefix = \"rows_\"\n")) return 1;
    return 0;
}
