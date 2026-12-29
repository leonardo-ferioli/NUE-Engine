// The machine's file system (host.hpp).
#include "files/host.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/storage.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>

namespace nue::legacy::ps4::system::files {
namespace {

namespace fs = std::filesystem;

// The native path of what is there; empty when there is none.
fs::path native(const Place& p, bool for_writing) {
    size_t bytes = 0;
    std::string text(1024, '\0');
    nue_result r = nue_vfs_resolve(p.host.c_str(), for_writing ? NUE_TRUE : NUE_FALSE, text.data(), text.size(), &bytes);
    if (r >= 0 && bytes > text.size()) {
        text.assign(bytes, '\0');
        r = nue_vfs_resolve(p.host.c_str(), for_writing ? NUE_TRUE : NUE_FALSE, text.data(), text.size(), &bytes);
    }
    if (r < 0) return {};
    return fs::path(reinterpret_cast<const char8_t*>(text.c_str()));     // UTF-8 on every system
}

// The clock of files counts from another year in every library (1601, 1970, 2174), and always from the beginning of a second.
std::chrono::seconds clocks_apart() {
    using namespace std::chrono;
    static const seconds apart = std::chrono::round<seconds>(fs::file_time_type::clock::now().time_since_epoch() - system_clock::now().time_since_epoch());
    return apart;
}

int32_t errno_of(const std::error_code& error) {
    if (!error) return 0;
    if (error == std::errc::no_such_file_or_directory) return kENOENT;
    if (error == std::errc::permission_denied || error == std::errc::operation_not_permitted) return kEPERM;
    if (error == std::errc::read_only_file_system) return kEROFS;
    return kEIO;
}

}  // namespace

int32_t errno_of(nue_result failed, int32_t otherwise) {
    switch (failed) {
    case NUE_ERR_NOT_FOUND: return kENOENT;
    case NUE_ERR_ACCESS_DENIED: return kEACCES;
    case NUE_ERR_ALREADY_EXISTS: return kEEXIST;
    case NUE_ERR_OUT_OF_MEMORY: return kENFILE;                          // of what is asked here only NUE's table of files is ever full
    default: return otherwise;
    }
}

int32_t set_read_only(const Place& p, bool read_only) {
    const fs::path path = native(p, true);
    if (path.empty()) return kEIO;
    std::error_code error;
    if (read_only) fs::permissions(path, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, error);
    else fs::permissions(path, fs::perms::owner_write, fs::perm_options::add, error);
    return errno_of(error);
}

int32_t set_times(const Place& p, int64_t modified_ns) {
    using namespace std::chrono;
    const fs::path path = native(p, true);
    if (path.empty()) return kEIO;
    std::error_code error;
    fs::last_write_time(path, fs::file_time_type(duration_cast<fs::file_time_type::duration>(nanoseconds(modified_ns)) + clocks_apart()), error);
    return errno_of(error);
}

bool time_of(const Place& p, int64_t& modified_ns) {
    using namespace std::chrono;
    const fs::path path = p.mount && !p.impossible ? native(p, false) : fs::path();
    if (path.empty()) return false;
    std::error_code error;
    const fs::file_time_type time = fs::last_write_time(path, error);
    if (error) return false;
    modified_ns = int64_t(duration_cast<nanoseconds>(time.time_since_epoch() - clocks_apart()).count());
    return true;
}

bool room(const Place& p, Room& out) {
    if (!p.mount) return false;
    Place at = place_of(p.mount->guest.empty() ? "/" : p.mount->guest);
    fs::path path = native(at, at.mount && at.mount->writable);
    std::error_code error;
    while (!path.empty() && !fs::exists(path, error) && path != path.parent_path()) path = path.parent_path();      // its folder has not been made yet
    if (path.empty()) return false;
    const fs::space_info space = fs::space(path, error);
    if (error) return false;
    out = {space.capacity, space.available};
    return true;
}

}  // namespace nue::legacy::ps4::system::files
