#include "process/log.hpp"

#include "nue/core.h"

#include <mutex>
#include <unordered_set>

namespace nue::legacy::ps4::system::process {

void log_once(const std::string& what) {
    static std::mutex mutex;
    static auto* said = new std::unordered_set<std::string>;
    { std::lock_guard lock(mutex); if (!said->insert(what).second) return; }
    NUE_LOGW("ps4", "%s", what.c_str());
}

}  // namespace nue::legacy::ps4::system::process
