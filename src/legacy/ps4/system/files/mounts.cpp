// The table of mounts (mounts.hpp).
#include "files/mounts.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <shared_mutex>
#include <utility>

namespace nue::legacy::ps4::system {
namespace files {
namespace {

struct Mounts { std::shared_mutex mutex; std::vector<std::shared_ptr<Mount>> list; };
Mounts& mounts() { static auto* m = new Mounts; return *m; }

// "data:x" has a root of NUE's before the colon; "C:/x" has not, and neither has "/mnt/a:b".
bool is_native(const std::string& host) {
    const size_t colon = host.find(':');
    if (colon == std::string::npos || colon < 2) return true;
    return !std::all_of(host.begin(), host.begin() + ptrdiff_t(colon), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

int32_t give_root(const Mount& m) {
    nue_mount_desc desc{};
    desc.struct_size = sizeof desc;
    desc.root = m.own_root.c_str();
    desc.native_path = m.native.c_str();
    desc.flags = m.writable ? NUE_MOUNT_CREATE_DIRECTORY : NUE_MOUNT_READ_ONLY;
    const nue_result r = nue_vfs_mount(&desc);
    if (r < 0) NUE_LOGW("ps4", "%s cannot be the folder %s: %s", m.guest.c_str(), m.native.c_str(), nue_result_name(r));
    return r < 0 ? kEIO : 0;
}

bool holds(const std::string& folder, const std::string& path) {         // both folded; the folder itself counts
    return path.size() >= folder.size() && !path.compare(0, folder.size(), folder) && (path.size() == folder.size() || path[folder.size()] == '/');
}

}  // namespace

std::string folded(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
    return text;
}

MountRef mount_of(const std::string& path) {
    MountRef found;
    {
        Mounts& all = mounts();
        std::shared_lock lock(all.mutex);
        for (const auto& m : all.list) if (holds(m->folded, path) && (!found || m->folded.size() > found->folded.size())) found = m;
    }
    // A host program that starts NUE after add_system(), or starts it again, has lost the roots that were made then.
    if (found && !found->own_root.empty() && !nue_vfs_has_root(found->own_root.c_str())) give_root(*found);
    return found;
}

std::vector<std::string> mounts_below(const std::string& path) {
    std::vector<std::string> names;
    Mounts& all = mounts();
    std::shared_lock lock(all.mutex);
    for (const auto& m : all.list) {
        if (m->folded.size() <= path.size() || !holds(path, m->folded)) continue;
        const std::string rest = m->guest.substr(path.size() + 1), name = rest.substr(0, rest.find('/'));
        if (std::none_of(names.begin(), names.end(), [&](const std::string& n) { return folded(n) == folded(name); })) names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace files

int32_t add_mount(const std::string& guest, const std::string& host, bool writable) {
    using namespace files;
    if (guest.empty() || guest[0] != '/' || host.empty()) return kEINVAL;
    auto m = std::make_shared<Mount>();
    m->guest = guest;
    while (!m->guest.empty() && m->guest.back() == '/') m->guest.pop_back();
    m->folded = folded(m->guest);
    m->writable = writable;
    m->package = m->folded == "/app0" || !m->folded.compare(0, 8, "/addcont");
    m->host = host;
    std::replace(m->host.begin(), m->host.end(), '\\', '/');
    if (m->host.back() != ':' && m->host.back() != '/') m->host += '/';

    Mounts& all = mounts();
    std::shared_ptr<Mount> before;
    int32_t error = 0;
    {
        std::unique_lock lock(all.mutex);
        const auto same = std::find_if(all.list.begin(), all.list.end(), [&](const auto& other) { return other->folded == m->folded; });
        if (same != all.list.end()) { before = *same; all.list.erase(same); }
        if (is_native(m->host)) {
            // The old root goes first, or NUE would keep its flags. Its open files do not mind.
            if (before && !before->own_root.empty()) nue_vfs_unmount(before->own_root.c_str(), nullptr);
            std::string name = "ps4";
            for (const char c : m->folded) name += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-';
            const auto taken = [&](const std::string& n) {
                return std::any_of(all.list.begin(), all.list.end(), [&](const auto& other) { return other->own_root == n; });
            };
            std::string free_name = name;
            for (int n = 2; taken(free_name); ++n) free_name = name + "-" + std::to_string(n);
            m->own_root = std::move(free_name);
            m->native = std::exchange(m->host, m->own_root + ":");
            error = give_root(*m);
        } else if (before && !before->own_root.empty()) {
            nue_vfs_unmount(before->own_root.c_str(), nullptr);
        }
        if (!error) all.list.push_back(m);
    }
    return error;
}

int32_t remove_mount(const std::string& guest, bool even_if_in_use) {
    using namespace files;
    std::string name = folded(guest);
    while (!name.empty() && name.back() == '/') name.pop_back();
    Mounts& all = mounts();
    std::unique_lock lock(all.mutex);
    const auto it = std::find_if(all.list.begin(), all.list.end(), [&](const auto& m) { return m->folded == name; });
    if (it == all.list.end()) return kENOENT;
    if (!even_if_in_use && (*it)->open.load() > 0) return kEBUSY;
    if (!(*it)->own_root.empty()) nue_vfs_unmount((*it)->own_root.c_str(), nullptr);
    all.list.erase(it);
    return 0;
}

}  // namespace nue::legacy::ps4::system
