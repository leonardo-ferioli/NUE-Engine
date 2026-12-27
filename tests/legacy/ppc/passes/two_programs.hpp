// The two programs of every guest here, `plain` and `fast`: the same words, recompiled without the passes and with all of them.
#pragma once
#include "guest_asm.hpp"
#include "passes/places.hpp"

#include <cstdio>

namespace nue::legacy::ppc::test {

// The compilers' helpers, at the addresses the configurations name: _restgpr_14 to _restgpr_31, which also restores LR and r1 and returns for its caller, and _savegpr_14
// to _savegpr_31. r11 is the caller's r1.
inline void add_helpers(Code& c, Cpu cpu) {
    const bool wide = cpu == Cpu::Cell;
    const auto at = [&](int r) { return (r - 32) * (wide ? 8 : 4); };
    std::vector<Word> restoring, saving;
    for (int r = 14; r <= 31; ++r) {
        restoring.push_back(i(wide ? Op::ld : Op::lwz, r, at(r), 11));
        saving.push_back(i(wide ? Op::std : Op::stw, r, at(r), 11));
    }
    for (const Word& w : {i(wide ? Op::ld : Op::lwz, 0, wide ? 16 : 4, 11), mtlr(0), mr(1, 11), blr()}) restoring.push_back(w);
    saving.push_back(blr());
    c.function("restgpr_14", restoring);
    c.skip_to(0x80003180);
    c.function("savegpr_14", saving);
    c.skip_to(0x80003200);
}

inline int save_both(Program p, char** argv) {
    std::string error;
    for (const char* name : {"plain", "fast"}) {
        p.name = name;
        if (!save(p, std::filesystem::path(argv[1]) / name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    }
    return 0;
}

}  // namespace nue::legacy::ppc::test
