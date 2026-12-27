// The second half of the loop "run, trace, translate again": runs each program of trace_guests.hpp as it was translated the first time, and writes the configuration that names the trace of that run. Nothing else is
// different.
#include "trace_support.hpp"

#include "sm83_ram_border.h"
#include "sm83_ram_generated.h"
#include "sm83_ram_over.h"
#include "sm83_ram_patch.h"
#include "sm83_ram_places.h"
#include "sm83_ram_transfer.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

struct First { const char* name; const Program* program; const char* rom; };
#define FIRST(name) {#name, &sm83_ram_##name##_program, NUE_GUEST_DIR_sm83_ram_##name "/sm83_ram_" #name ".gb"}
static const First kFirst[] = {FIRST(patch), FIRST(over), FIRST(transfer), FIRST(border), FIRST(generated), FIRST(places)};
static_assert(sizeof kFirst / sizeof kFirst[0] == sizeof kMemoryGuests / sizeof kMemoryGuests[0]);

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    bool good = true;
    for (size_t n = 0; n < sizeof kFirst / sizeof kFirst[0]; ++n) {
        const MemoryGuest& g = kMemoryGuests[n];
        const std::vector<uint8_t> rom = read_bytes(kFirst[n].rom);
        if (std::string(g.name) != kFirst[n].name || rom.size() != 0x10000) { std::printf("%s is not there\n", kFirst[n].rom); return 1; }
        Trace trace;
        Console machine(rom);
        machine.c.program = kFirst[n].program;
        trace.watch(machine.c);
        run(machine.c, uint64_t(g.cycles) * 8);
        std::printf("%s\n%s%s", g.name, trace.report(machine.c, 5).c_str(), trace.write().c_str());
        const std::string name = "sm83_ram_" + std::string(g.name) + "_again";
        good = good && write_bytes(folder + name + ".gb", rom) && write_text(folder + name + ".trace", trace.write()) &&
               write_text(folder + name + ".toml", configuration(name, rom) + "allow_unresolved = true\ntraces = [\"" + name + ".trace\"]\n");
    }
    if (!good) std::printf("cannot write in %s\n", folder.c_str());
    return good ? 0 : 1;
}
