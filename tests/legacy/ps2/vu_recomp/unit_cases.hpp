// Which cases of tests/legacy/ps2/vu/test_unit.cpp are run with translations: all but the two that bring translations of their own, which are functions that only count, or listen to VectorUnit::met themselves.
#pragma once

#include <cstring>

namespace vu_test {
inline bool runs_with_translations(const char* name) { return std::strcmp(name, "translations_stand_for_their_programs") != 0 && std::strcmp(name, "programs_that_were_met") != 0; }
}  // namespace vu_test

#undef RUN
#define RUN(name) do { if (vu_test::runs_with_translations(#name)) { std::printf("[ test] %s\n", #name); name(); } } while (0)
