#include "process/title_parameters.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <atomic>
#include <mutex>
#include <span>

namespace nue::legacy::ps4::system::process {
namespace {

bool read(loader::ParamSfo& out) {
    std::string path;
    if (!services().resolve_path("/app0/sce_sys/param.sfo", false, path)) return false;
    void* data = nullptr;
    size_t bytes = 0;
    if (nue_file_load(path.c_str(), &data, &bytes) != NUE_OK) return false;
    std::string error;
    const bool good = loader::parse_param_sfo({static_cast<const uint8_t*>(data), bytes}, out, error);
    if (!good) NUE_LOGW("ps4", "param.sfo cannot be read: %s", error.c_str());
    nue_free(data);
    return good;
}

}  // namespace

const loader::ParamSfo& title_parameters() {
    static const loader::ParamSfo none;
    static std::atomic<const loader::ParamSfo*> found{nullptr};
    static std::mutex mutex;
    if (const auto* p = found.load(std::memory_order_acquire)) return *p;
    std::lock_guard lock(mutex);
    if (const auto* p = found.load(std::memory_order_acquire)) return *p;
    auto* fresh = new loader::ParamSfo;
    if (!read(*fresh)) { delete fresh; return none; }                       // asked again the next time: the title's files may be mounted by then
    found.store(fresh, std::memory_order_release);
    return *fresh;
}

std::string title_id() { return title_parameters().text("TITLE_ID", system_configuration().title_id); }

}  // namespace nue::legacy::ps4::system::process
