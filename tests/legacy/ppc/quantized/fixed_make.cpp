// Writes and recompiles the guest of fixed.hpp. In "on" the recompiler is told what the analysis has to find: the GQRs that nobody writes, and the stores to the pipe.
#include "quantized/fixed_guest.hpp"
#include "recomp/unit.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const std::string name : {"on", "off"}) {
        const bool on = name == "on";
        tool::Unit u;
        u.options.program = folder / name;
        u.options.out = folder / "code" / name;
        u.options.static_gqr = on;
        u.options.slow_above = kFixedSlow;
        u.options.gather_pipe = kFixedPipe;
        std::copy(std::begin(kSystemGqr), std::end(kSystemGqr), u.options.gqr);
        if (!save(test::fixed_program(name), u.options.program, &error) || !tool::open_program(u, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
        tool::find_functions(u);
        for (int n = 0; n < 8; ++n) u.gqr_known[n] = !kWrittenGqr[n];
        u.pipe_stores.clear();
        if (on) for (const FunctionSeed& f : u.program.functions) if (f.name.rfind("pipe ", 0) == 0) u.pipe_stores.insert(f.address);
        if (!tool::write_files(u, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
        for (const std::string& p : u.problems) std::fprintf(stderr, "%s\n", p.c_str());
        if (!u.problems.empty()) return 1;
    }
    return 0;
}
