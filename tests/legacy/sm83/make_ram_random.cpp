// The cartridge of trace_random.hpp with one trace of all its programs, run by interpretation.
#include "trace_random.hpp"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string stem = std::string(argv[1]) + "/sm83_ram_random";
    const RewrittenPrograms programs;
    TraceOptions options;
    options.versions = 1000;                                       // the programs all lie at the same address, and each has code of its own there
    Trace trace(options);
    for (unsigned n = 0; n < RewrittenPrograms::kPrograms; ++n) {
        Console machine(programs.rom());
        programs.start(machine, n);
        trace.watch(machine.c);
        run(machine.c, RewrittenPrograms::kUntil);
    }
    std::printf("%zu runs, %zu places of the ROM\n", trace.runs().size(), trace.places().size());
    const std::string toml = configuration("sm83_ram_random", programs.rom()) + "allow_unresolved = true\ntraces = [\"sm83_ram_random.trace\"]\n";
    return write_bytes(stem + ".gb", programs.rom()) && write_text(stem + ".trace", trace.write()) && write_text(stem + ".toml", toml) ? 0 : 1;
}
