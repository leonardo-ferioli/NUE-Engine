#include "nue_legacy/arm/stop.hpp"
#include "nue/core.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
#include <utility>

namespace nue::legacy::arm {

static std::atomic<StopHandler> g_handler{nullptr};

StopHandler set_stop_handler(StopHandler handler) { return g_handler.exchange(handler); }

void stop(const char* format, ...) {
    char text[1024];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof text, format, list);
    va_end(list);
    nue_log_write(NUE_LOG_FATAL, "arm", nullptr, 0, "%s", text);
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text);
    std::fflush(stderr);
    if (const StopHandler handler = g_handler.load()) handler(text);
    std::abort();
}

bool first_time(const char* what, uint64_t which) {
    static std::mutex mutex;
    static std::set<std::pair<std::string, uint64_t>> said;
    std::lock_guard<std::mutex> lock(mutex);
    return said.emplace(what, which).second;
}

}  // namespace nue::legacy::arm
