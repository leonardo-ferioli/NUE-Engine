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
    va_list list;
    va_start(list, format);
    va_list again;
    va_copy(again, list);
    const int length = std::vsnprintf(nullptr, 0, format, list);
    va_end(list);
    std::string text(size_t(length > 0 ? length : 0) + 1, '\0');            // a backtrace may be long
    std::vsnprintf(text.data(), text.size(), format, again);
    va_end(again);
    text.pop_back();
    while (!text.empty() && text.back() == '\n') text.pop_back();
    nue_log_write(NUE_LOG_FATAL, "arm", nullptr, 0, "%s", text.c_str());
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text.c_str());
    std::fflush(stderr);
    if (const StopHandler handler = g_handler.load()) handler(text.c_str());
    std::abort();
}

bool first_time(const char* what, uint64_t which) {
    static std::mutex mutex;
    static std::set<std::pair<std::string, uint64_t>> said;
    std::lock_guard<std::mutex> lock(mutex);
    return said.emplace(what, which).second;
}

}  // namespace nue::legacy::arm
