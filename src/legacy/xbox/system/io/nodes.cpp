// Between a path of the console and a file of the host.
#include "io/marks.hpp"
#include "io/requests.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr int64_t kSecond = 10'000'000;                             // in 100 ns
constexpr int64_t kUnix = 11'644'473'600 * kSecond;                 // 1970
constexpr int64_t kFirst = 12'591'158'400 * kSecond, kLast = 16'630'444'798 * kSecond;      // 2000, and the end of 2127: seven bits for the year

std::string without_slash(std::string path) {
    if (path.size() > 1 && path.back() == '\\') path.pop_back();
    return path;
}
bool stat_of(const Volume& v, std::string_view path, nue_stat& s) {
    NUE_STRUCT_INIT(&s);
    return NUE_SUCCEEDED(nue_vfs_stat(host_path(v, path).c_str(), &s)) && (s.kind == NUE_ENTRY_FILE || s.kind == NUE_ENTRY_DIRECTORY);
}
nue_bool NUE_CALL any_entry(void* userdata, const nue_dir_entry*) { *static_cast<bool*>(userdata) = true; return NUE_FALSE; }
}  // namespace

int64_t rounded_date(int64_t date) { return std::clamp(date, kFirst, kLast) / (2 * kSecond) * (2 * kSecond); }
int64_t console_date(int64_t unix_ms) { return rounded_date(kUnix + unix_ms * 10'000); }

NtStatus status_of(nue_result r) {
    if (NUE_SUCCEEDED(r)) return kStatusSuccess;
    switch (r) {
        case NUE_ERR_NOT_FOUND: return kStatusObjectNameNotFound;
        case NUE_ERR_ACCESS_DENIED: return kStatusAccessDenied;
        case NUE_ERR_ALREADY_EXISTS: return kStatusObjectNameCollision;
        case NUE_ERR_OUT_OF_MEMORY: return kStatusInsufficientResources;
        case NUE_ERR_END_OF_DATA: return kStatusEndOfFile;
        default: return kStatusIoDeviceError;
    }
}

void remember(Volume& v, const std::shared_ptr<Node>& node) {
    std::erase_if(v.nodes, [](const auto& n) { return n.second.expired(); });
    v.nodes[Objects::key(node->path)] = node;
}

NtStatus node_at(Kernel& k, Volume& v, const std::string& given, std::shared_ptr<Node>& node) {
    const std::string path = without_slash(given);
    if (const auto n = v.nodes.find(Objects::key(path)); n != v.nodes.end()) {
        if ((node = n->second.lock())) return kStatusSuccess;
    }
    node = std::make_shared<Node>(v, path);
    if (path.size() <= 1) {                                         // the volume, and its root directory: there also before the host has the folder
        node->directory = !path.empty();
        node->creation = node->access = node->write = rounded_date(int64_t(k.system_time_at_start));
        node->attributes = v.kind == Volume::Kind::Disc ? kReadOnly : 0;
        node->size = path.empty() ? v.bytes : 0;
        return kStatusSuccess;
    }
    nue_stat s;
    if (!stat_of(v, path, s)) {
        node.reset();
        const std::string_view parent = parent_of(path);
        return parent == "\\" || (stat_of(v, parent, s) && s.kind == NUE_ENTRY_DIRECTORY) ? kStatusObjectNameNotFound : kStatusObjectPathNotFound;
    }
    node->directory = s.kind == NUE_ENTRY_DIRECTORY;
    node->size = node->directory ? 0 : s.size;
    node->write = node->access = console_date(s.modified_unix_ms);
    node->creation = s.created_unix_ms ? console_date(s.created_unix_ms) : node->write;
    node->attributes = v.kind == Volume::Kind::Disc || (s.read_only && !node->directory) ? kReadOnly : 0;
    if (const Mark* const m = mark_of(v, path, node->directory, s.modified_unix_ms)) {
        node->attributes = m->attributes;
        node->creation = m->creation;
        node->access = m->access;
        node->write = m->write;
        node->dated = true;
    }
    return kStatusSuccess;
}

NtStatus open_host_file(Node& node, bool create) {
    if (node.file || node.directory || node.path.empty()) return kStatusSuccess;
    const std::string path = host_path(*node.volume, node.path);
    if (node.volume->kind != Volume::Kind::Disc) {
        const nue_result r = nue_file_open(path.c_str(), NUE_OPEN_READ | NUE_OPEN_WRITE | (create ? NUE_OPEN_CREATE | NUE_OPEN_TRUNCATE : 0u), &node.file);
        node.writable = NUE_SUCCEEDED(r);
        if (node.writable || create) return status_of(r);
        node.file = 0;
    }
    const nue_result r = nue_file_open(path.c_str(), NUE_OPEN_READ, &node.file);
    if (NUE_FAILED(r)) node.file = 0;
    return status_of(r);
}

NtStatus set_size(Kernel& k, Node& node, uint64_t bytes) {
    if (const NtStatus status = open_host_file(node); status != kStatusSuccess) return status;
    if (!node.writable) return kStatusMediaWriteProtected;
    if (!take_clusters(k, *node.volume, clusters(node.size), clusters(bytes))) return kStatusDiskFull;
    settle(k, node);
    if (const nue_result r = nue_file_set_size(node.file, bytes); NUE_FAILED(r)) {
        take_clusters(k, *node.volume, clusters(bytes), clusters(node.size));
        return status_of(r);
    }
    node.size = bytes;
    return kStatusSuccess;
}

bool empty_directory(const Node& node) {
    bool any = false;
    nue_vfs_list(host_path(*node.volume, node.path).c_str(), any_entry, &any);
    return !any;
}
NtStatus remove(Kernel& k, Node& node) {
    Volume& v = *node.volume;
    settle(k, node);
    if (node.file) nue_file_close(node.file);
    node.file = 0;
    const std::string path = host_path(v, node.path);
    if (const nue_result r = nue_vfs_remove(path.c_str()); NUE_FAILED(r)) {
        k.bridge.log("xbox: the host does not delete " + path + ": " + nue_result_name(r));
        return status_of(r);
    }
    take_clusters(k, v, node.directory ? 1 : clusters(node.size), 0);
    node.deleted = true;
    v.nodes.erase(Objects::key(node.path));
    drop_marks(v, node.path);
    return kStatusSuccess;
}

}  // namespace nue::legacy::xbox::system::io
