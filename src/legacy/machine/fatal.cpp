#include "nue_legacy/machine/fatal.hpp"

#include "nue/core.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace nue::legacy::machine {

static std::atomic<FatalHandler> g_handler{nullptr};

void set_fatal_handler(FatalHandler handler) { g_handler.store(handler); }

void fatal(const char* format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    nue_log_write(NUE_LOG_FATAL, "legacy", nullptr, 0, "%s", text);
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text);
    std::fflush(stderr);
    if (FatalHandler handler = g_handler.load()) handler(text);
    std::abort();
}

}  // namespace nue::legacy::machine
