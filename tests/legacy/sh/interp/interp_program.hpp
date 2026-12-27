// What nue_sh_recomp writes about a program, for one that nobody translated: a CodeModule with a single function, which interprets from wherever it is entered. The tests of the recompiler run on it unchanged, with the results that
// they expect of generated code. The file that includes this has defined, as a generated <name>.h does,
//   SH_PROFILE, SH_MEMORY
// and besides
//   INTERPRETED_BEGIN, INTERPRETED_END        where code can be
#pragma once

#include "nue_legacy/sh/interp/fall_back.hpp"
#include "nue_legacy/sh/recomp.h"

namespace nue::legacy::sh::test {

inline void interpreted(Context& ctx, uint8_t* base) {
    static const interp::Interpreter interpreter(SH_PROFILE, interp::make_access<SH_MEMORY>());
    static const FunctionTable nothing(SH_MEMORY::code_mask);
    ++ctx.resumed;                                               // every address is a label
    interp::fall_back(interpreter, nothing, ctx, base);
}
inline constexpr CodeEntry kInterpretedEntries[] = {{0, uint32_t(INTERPRETED_END) - uint32_t(INTERPRETED_BEGIN), &interpreted}};
inline constexpr CodeSection kInterpretedSections[] = {{"interpreted", INTERPRETED_BEGIN, uint32_t(INTERPRETED_END) - uint32_t(INTERPRETED_BEGIN), nullptr, 0, 0, 0, kInterpretedEntries, 1, true}};
inline constexpr CodeModule kInterpretedModule = {kCodeModuleVersion, SH_PROFILE, "interpreted", 0, kInterpretedSections, 1};

}  // namespace nue::legacy::sh::test
