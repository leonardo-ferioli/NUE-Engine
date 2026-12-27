// How the ARM consoles stop a guest that cannot go on: with a sentence in NUE's log and on stderr, never in silence.
#pragma once
#include <cstdint>

namespace nue::legacy::arm {

// The handler may show the text; it does not return. Tests set one that throws. Without one the program ends. The first line is the sentence; a stop of recompiled code has
// the guest's registers and its waiting calls below it (a32/run.hpp, a32_backtrace).
using StopHandler = void (*)(const char* text);
StopHandler set_stop_handler(StopHandler handler);                              // the one before it
#if defined(__clang__) || defined(__GNUC__)
[[noreturn]] void stop(const char* format, ...) __attribute__((format(printf, 1, 2)));
#else
[[noreturn]] void stop(const char* format, ...);
#endif

// "said once": what a layer accepts and ignores, or answers without doing it, is named in the log the first time only. True the first time.
bool first_time(const char* what, uint64_t which = 0);

}  // namespace nue::legacy::arm
