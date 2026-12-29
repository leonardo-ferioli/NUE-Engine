#include "find.hpp"
#include "peek.hpp"
#include "nue_legacy/arm/a64/run.hpp"

#include <cstdio>

namespace nue::legacy::arm {

std::string a64_backtrace(const A64Context& c, uint32_t most) {
    std::string text;
    char part[128];
    const auto hex = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    for (int n = 0; n < 32; n += 4) {
        std::snprintf(part, sizeof part, n < 28 ? "  x%-2d %016llx     %016llx     %016llx     %016llx\n" : "  x%-2d %016llx x29 %016llx x30 %016llx sp  %016llx\n", n, hex(c.x[n]), hex(c.x[n + 1]),
                      hex(c.x[n + 2]), hex(c.x[n + 3]));
        text += part;
    }
    std::snprintf(part, sizeof part, "  n %u z %u c %u v %u, fpcr %llx, tpidrro %llx\n", c.n, c.z, c.c, c.o, hex(c.fpcr), hex(c.tpidrro));
    text += part;

    // A frame record is two words: the record of the caller, and where the function returns to. x29 points at the innermost one. The stack grows down, so each lies above
    // the last; what does not is no record.
    const a64_run::Peek peek;
    const auto line = [&](uint64_t from, uint64_t frame) {
        text += from == kA64HostAddress ? "  from the host" : "  from " + a64_run::where(c, from);
        std::snprintf(part, sizeof part, ", frame %llx\n", hex(frame));
        text += part;
    };
    uint64_t frame = c.x[29], last = 0;
    uint32_t lines = 0, same = 0;
    const auto repeated = [&] { if (same) { std::snprintf(part, sizeof part, "  ... the same %u more times\n", same); text += part; } same = 0; };
    for (uint32_t depth = 0; frame; ++depth) {
        uint64_t record[2];
        if (frame & 7 || !peek.read(frame, record, sizeof record)) { repeated(); std::snprintf(part, sizeof part, "  no frame record at %llx\n", hex(frame)); return text + part; }
        if (!record[1]) break;                                              // the first function of a thread
        if (depth && record[1] == last) ++same;                             // a recursion
        else {
            repeated();
            if (lines++ == most) return text + "  ... and more\n";
            line(record[1], frame);
        }
        last = record[1];
        if (depth == 100000) { repeated(); return text + "  ... and more\n"; }
        if (record[0] && record[0] <= frame) { repeated(); std::snprintf(part, sizeof part, "  the next frame record is said to be at %llx, below\n", hex(record[0])); return text + part; }
        frame = record[0];
    }
    repeated();
    return text;
}

}  // namespace nue::legacy::arm
