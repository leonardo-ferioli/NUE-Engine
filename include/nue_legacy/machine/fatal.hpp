// Something the layers cannot go on from: a call to code that does not exist, a command nobody answers. The text goes to NUE's log and to stderr, then to the handler, which must not return (if it does, or
// there is none, the process is aborted). Tests install one that ends the test with a readable line.
#pragma once

#include "nue/base.h"

namespace nue::legacy::machine {

using FatalHandler = void (*)(const char* text);
void set_fatal_handler(FatalHandler handler);
[[noreturn]] void fatal(const char* format, ...) NUE_PRINTF_LIKE(1, 2);

}  // namespace nue::legacy::machine
