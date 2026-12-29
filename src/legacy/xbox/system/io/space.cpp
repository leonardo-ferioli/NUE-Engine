// How full a partition is. The console says it in clusters of 16 KiB, and titles say it in blocks to the player: a file takes whole ones, a directory one for each 256 entries.
#include "io/volume.hpp"

#include <algorithm>
#include <filesystem>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint64_t kEntriesOfACluster = kCluster / 64;

struct Listed { std::vector<std::string> directories; uint64_t entries = 0, clusters = 0; };
nue_bool NUE_CALL count_entry(void* userdata, const nue_dir_entry* e) {
    Listed& l = *static_cast<Listed*>(userdata);
    ++l.entries;
    if (e->kind == NUE_ENTRY_DIRECTORY) l.directories.emplace_back(e->name);
    else l.clusters += clusters(e->size);
    return NUE_TRUE;
}
uint64_t count(const std::string& folder) {
    Listed l;
    if (NUE_FAILED(nue_vfs_list(folder.c_str(), count_entry, &l))) return 1;
    uint64_t sum = l.clusters + 1 + l.entries / kEntriesOfACluster;
    for (const std::string& d : l.directories) sum += count(folder + '/' + d);
    return sum;
}

// What the host's disk has left where the folder is or will be. All there is when nobody can say.
uint64_t host_bytes(const Volume& v) {
    size_t size = 0;
    std::string native(1024, '\0');
    if (NUE_FAILED(nue_vfs_resolve(v.folder.c_str(), NUE_TRUE, native.data(), native.size(), &size))) return ~0ull;
    native.resize(native.find('\0') == std::string::npos ? native.size() : native.find('\0'));
    std::filesystem::path p(std::u8string(native.begin(), native.end()));
    for (std::error_code code; !p.empty(); p = p.parent_path()) {
        const std::filesystem::space_info s = std::filesystem::space(p, code);
        if (!code) return s.available;
        if (p == p.parent_path()) break;
    }
    return ~0ull;
}
}  // namespace

// Without the superblock and the table, which has 2 or 4 bytes for each cluster and whole pages.
uint64_t all_clusters(const Volume& v) {
    const uint64_t entries = v.bytes / kCluster + 1, table = (entries * (entries < 65520 ? 2 : 4) + 4095) & ~4095ull;
    return v.bytes > 4096 + table ? (v.bytes - 4096 - table) / kCluster : 0;
}
uint64_t free_clusters(Kernel&, Volume& v) {
    if (v.kind != Volume::Kind::Fatx) return 0;
    if (!v.counted) {
        v.used = count(v.folder);
        v.counted = true;
    }
    const uint64_t all = all_clusters(v);
    return std::min(all > v.used ? all - v.used : 0, host_bytes(v) / kCluster);
}
bool take_clusters(Kernel& k, Volume& v, uint64_t before, uint64_t after) {
    if (after > before && after - before > free_clusters(k, v)) return false;       // counts, if nobody has yet
    if (v.counted) v.used = v.used + after > before ? v.used + after - before : 0;
    return true;
}
void set_partition_bytes(Kernel& k, uint32_t number, uint64_t bytes) { k.state<Drives>().partition(number).bytes = bytes; }

}  // namespace nue::legacy::xbox::system::io
