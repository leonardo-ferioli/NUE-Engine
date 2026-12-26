// Virtual file system: roots and mounts, path normalisation and case-insensitive resolution, file handle table, directories.
#include "internal/vfs_internal.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace nuei {

namespace {

struct Mount {
    std::string native;                                   // directory, or the provider's name
    nue_mount_flags flags = 0;                            // a provider's always have NUE_MOUNT_READ_ONLY
    std::shared_ptr<Provider> provider;
};

struct DirCache {
    std::map<std::string, std::string> folded_to_actual;
    std::chrono::steady_clock::time_point built;   // real clock on purpose: nue_time_ns() may be a frozen virtual clock
};

struct VfsState {
    std::mutex mutex;                                     // mounts + directory cache
    std::map<std::string, std::vector<Mount>> roots;      // root name (lower case) -> mounts, highest priority first
    std::map<std::string, DirCache> dir_cache;

    std::mutex files_mutex;
    std::vector<std::shared_ptr<FileObj>> files;          // slot i -> id low half i+1
    std::vector<uint16_t> generations;
    std::vector<uint32_t> free_slots;

    struct MapRecord { OsMapping mapping; bool heap_copy = false; };
    std::mutex maps_mutex;
    std::map<const void*, MapRecord> maps;                // live nue_file_map results, keyed by the data pointer handed to the caller

    std::string owned_temp;   // per-process scratch folder created by vfs_init (removed at shutdown); empty when the platform or portable mode provides it
};

VfsState& V() {
    static VfsState* v = new VfsState();
    return *v;
}

bool valid_root_name(const std::string& r) {
    if (r.empty()) return false;
    for (char c : r) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    return true;
}

std::string lower_ascii(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

bool native_exists(const std::string& p) { nue_stat st; return os_stat_path(p, &st); }

bool native_is_dir(const std::string& p) { nue_stat st; return os_stat_path(p, &st) && st.kind == NUE_ENTRY_DIRECTORY; }

// Case-insensitive lookup of `name` inside `dir` through the directory cache. A miss triggers one fresh listing unless the cached one is younger than
// kTrustMs (repeated lookups of names that do not exist must not list a big directory every time). Everything the VFS itself creates, renames or removes
// invalidates the affected directories immediately, so only changes made behind the VFS's back can be missed, and only for kTrustMs.
bool match_in_dir(const std::string& dir, const std::string& name, std::string* actual) {
    constexpr int kTrustMs = 100;
    VfsState& v = V();
    const std::string key = fold_case_utf8(name);
    bool need_build = false;
    {
        std::lock_guard<std::mutex> lock(v.mutex);
        auto it = v.dir_cache.find(dir);
        if (it != v.dir_cache.end()) {
            auto f = it->second.folded_to_actual.find(key);
            if (f != it->second.folded_to_actual.end()) { *actual = f->second; return true; }
            auto age = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - it->second.built).count();
            need_build = age >= kTrustMs;
            if (!need_build) return false;
        } else need_build = true;
    }
    std::vector<OsDirEntry> entries;
    if (!os_list_dir(dir, &entries)) return false;
    DirCache dc;
    for (const OsDirEntry& e : entries) dc.folded_to_actual.emplace(fold_case_utf8(e.name), e.name);
    dc.built = std::chrono::steady_clock::now();
    auto f = dc.folded_to_actual.find(key);
    const bool found = f != dc.folded_to_actual.end();
    if (found) *actual = f->second;
    std::lock_guard<std::mutex> lock(v.mutex);
    v.dir_cache[dir] = std::move(dc);
    return found;
}


// Drops the cached listings of the parent of `native` and of every ancestor above it (a parent directory may have been created by this very operation).
void invalidate_parent_of(const std::string& native) {
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.mutex);
    for (auto it = v.dir_cache.begin(); it != v.dir_cache.end();) {
        const std::string& k = it->first;
        bool ancestor = native.size() > k.size() && native.compare(0, k.size(), k) == 0 && native[k.size()] == '/';
        if (ancestor) it = v.dir_cache.erase(it); else ++it;
    }
}

std::vector<std::string> split_segments(const std::string& rel) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i <= rel.size()) {
        size_t j = rel.find('/', i);
        if (j == std::string::npos) j = rel.size();
        if (j > i) out.push_back(rel.substr(i, j - i));
        i = j + 1;
    }
    return out;
}

// Resolve `rel` below `base`. must_exist: fail if some segment cannot be found; otherwise unknown trailing segments are appended verbatim.
bool resolve_in_mount(const Mount& m, const std::string& rel, bool must_exist, std::string* out) {
    std::string cur = m.native;
    const std::vector<std::string> segs = split_segments(rel);
    for (size_t i = 0; i < segs.size(); ++i) {
        std::string cand = native_join(cur, segs[i]);
        if (native_exists(cand)) { cur = cand; continue; }
        std::string actual;
        if (!(m.flags & NUE_MOUNT_CASE_SENSITIVE) && match_in_dir(cur, segs[i], &actual)) { cur = native_join(cur, actual); continue; }
        if (must_exist) return false;
        for (size_t k = i; k < segs.size(); ++k) cur = native_join(cur, segs[k]);
        break;
    }
    *out = cur;
    return true;
}

const char* kWritableRoots[] = {"user", "cache", "temp", "settings"};

}  // namespace

std::string native_join(const std::string& base, const std::string& rel) {
    if (rel.empty()) return base;
    if (base.empty()) return rel;
    if (base.back() == '/' || base.back() == '\\') return base + rel;
    return base + "/" + rel;
}

bool normalize_relative(const std::string& rel, std::string* out) {
    std::vector<std::string> stack;
    std::string s = rel;
    std::replace(s.begin(), s.end(), '\\', '/');
    for (const std::string& seg : split_segments(s)) {
        if (seg == ".") continue;
        if (seg == "..") { if (stack.empty()) return false; stack.pop_back(); continue; }
        stack.push_back(seg);
    }
    std::string r;
    for (size_t i = 0; i < stack.size(); ++i) { if (i) r += '/'; r += stack[i]; }
    *out = r;
    return true;
}

bool split_root(const std::string& path, std::string* root, std::string* rel) {
    size_t colon = path.find(':');
    if (colon == std::string::npos || colon < 2) return false;   // "C:\x" has a one-letter prefix: native drive path
    std::string r = path.substr(0, colon);
    if (!valid_root_name(r)) return false;
    *root = lower_ascii(r);
    *rel = path.substr(colon + 1);
    return true;
}

// The mounts of a "root:rel" path, highest priority first, and its normalised relative part.
static nue_result mounts_of(const std::string& path, const std::string& root, const std::string& rel, std::vector<Mount>* mounts, std::string* norm) {
    if (!normalize_relative(rel, norm)) return fail(NUE_ERR_ACCESS_DENIED, "path '%s' climbs above its root", path.c_str());
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.mutex);
    auto it = v.roots.find(root);
    if (it == v.roots.end()) return fail(NUE_ERR_NOT_FOUND, "unknown storage root '%s' in path '%s'", root.c_str(), path.c_str());
    *mounts = it->second;
    return NUE_OK;
}

static nue_result provider_stat(const Provider& p, const std::string& rel, nue_stat* out) {
    std::memset(out, 0, sizeof(*out));
    out->struct_size = uint32_t(sizeof(*out));
    nue_result r = p.ops.stat(p.userdata, rel.c_str(), out);
    if (NUE_SUCCEEDED(r)) out->read_only = NUE_TRUE;
    return r;
}

nue_result locate(const std::string& path, Location* out) {
    *out = Location();
    std::string root, rel, norm;
    if (!split_root(path, &root, &rel)) { out->native = path; return NUE_OK; }   // native path: untouched
    std::vector<Mount> mounts;
    if (nue_result r = mounts_of(path, root, rel, &mounts, &norm); NUE_FAILED(r)) return r;
    for (const Mount& m : mounts) {
        if (m.provider) {
            nue_stat st;
            nue_result r = provider_stat(*m.provider, norm, &st);
            if (r == NUE_ERR_NOT_FOUND) continue;
            if (NUE_FAILED(r)) return fail(r, "'%s' cannot be looked up in '%s'", norm.c_str(), m.native.c_str());
            out->provider = m.provider;
            out->rel = norm;
            return NUE_OK;
        }
        if (resolve_in_mount(m, norm, true, &out->native)) return NUE_OK;
    }
    return fail(NUE_ERR_NOT_FOUND, "'%s' was not found in root '%s'", norm.c_str(), root.c_str());
}

nue_result stat_location(const Location& at, nue_stat* out) {
    if (at.provider) return provider_stat(*at.provider, at.rel, out);
    return os_stat_path(at.native, out) ? NUE_OK : NUE_ERR_NOT_FOUND;
}

nue_result open_location(const Location& at, nue_open_flags flags, FileObj* out) {
    out->flags = flags;
    if (!at.provider) {
        out->native_path = at.native;
        return os_file_open(at.native, flags, &out->handle);
    }
    void* file = nullptr;
    uint64_t size = 0;
    nue_result r = at.provider->ops.open(at.provider->userdata, at.rel.c_str(), &file, &size);
    if (NUE_FAILED(r)) return r;
    out->provider_file = file;
    out->provider_size = size;
    out->provider = at.provider;   // last: from here on the destructor closes the file
    return NUE_OK;
}

nue_result resolve_path(const std::string& path, bool for_write, std::string* native_out) {
    if (!for_write) {
        Location at;
        nue_result r = locate(path, &at);
        if (NUE_FAILED(r)) return r;
        if (at.provider) return fail(NUE_ERR_UNSUPPORTED, "'%s' is inside '%s' and has no native path", path.c_str(), at.provider->name.c_str());
        *native_out = at.native;
        return NUE_OK;
    }
    std::string root, rel, norm;
    if (!split_root(path, &root, &rel)) { *native_out = path; return NUE_OK; }   // native path: untouched
    std::vector<Mount> mounts;
    if (nue_result r = mounts_of(path, root, rel, &mounts, &norm); NUE_FAILED(r)) return r;
    for (const Mount& m : mounts) {
        if (m.flags & NUE_MOUNT_READ_ONLY) continue;
        return resolve_in_mount(m, norm, false, native_out) ? NUE_OK : NUE_ERR_FAILED;
    }
    return fail(NUE_ERR_ACCESS_DENIED, "storage root '%s' is read-only", root.c_str());
}

std::string resolve_native_path(const char* path, bool for_write) {
    if (!path) return std::string();
    std::string out;
    return NUE_SUCCEEDED(resolve_path(path, for_write, &out)) ? out : std::string();
}

std::shared_ptr<FileObj> file_from_id(nue_file id) {
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.files_mutex);
    uint32_t idx = (id & 0xFFFFu);
    if (idx == 0 || idx > v.files.size()) return nullptr;
    if (v.generations[idx - 1] != (id >> 16)) return nullptr;
    return v.files[idx - 1];
}

// ---- roots at init ---------------------------------------------------------------------------------------------------------------

namespace {

void add_mount(const std::string& root, const std::string& native, nue_mount_flags flags, bool front) {
    std::string clean = native;
    std::replace(clean.begin(), clean.end(), '\\', '/');
    while (clean.size() > 1 && clean.back() == '/' && !(clean.size() == 3 && clean[1] == ':')) clean.pop_back();
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.mutex);
    auto& list = v.roots[lower_ascii(root)];
    for (const Mount& m : list) if (!m.provider && m.native == clean) return;
    Mount m;
    m.native = clean;
    m.flags = flags;
    if (front) list.insert(list.begin(), m); else list.push_back(m);
}

std::string generic_user_dir(const InitInfo& info) {
#if defined(NUE_PLATFORM_WINDOWS)
    std::string base = os_getenv("LOCALAPPDATA");
    if (base.empty()) base = os_getenv("APPDATA");
#elif defined(NUE_PLATFORM_MACOS)
    std::string base = os_getenv("HOME");
    if (!base.empty()) base += "/Library/Application Support";
#else
    std::string base = os_getenv("XDG_DATA_HOME");
    if (base.empty() && !os_getenv("HOME").empty()) base = os_getenv("HOME") + "/.local/share";
#endif
    if (base.empty()) base = os_temp_dir();
    std::replace(base.begin(), base.end(), '\\', '/');
    return native_join(native_join(base, info.org_name), info.app_id);
}

std::string root_from_platform(nue_root_kind kind, const InitInfo& info) {
    const nue_platform_ops* p = platform();
    if (!p || !p->storage_root) return std::string();
    char buf[1024];
    size_t needed = 0;
    nue_init_desc d = info.desc;
    // the platform layer reads strings through the desc: provide the stored copies
    d.app_name = info.app_name.c_str(); d.app_id = info.app_id.c_str(); d.org_name = info.org_name.c_str();
    d.game_data_path = info.game_data_path.empty() ? nullptr : info.game_data_path.c_str();
    d.user_data_path = info.user_data_path.empty() ? nullptr : info.user_data_path.c_str();
    if (NUE_FAILED(p->storage_root(kind, &d, buf, sizeof(buf), &needed)) || needed == 0 || needed > sizeof(buf)) return std::string();
    return buf;
}

}  // namespace

void vfs_init(const InitInfo& info) {
    { VfsState& v = V(); std::lock_guard<std::mutex> lock(v.mutex); v.roots.clear(); v.dir_cache.clear(); v.owned_temp.clear(); }

    // data (read-only): explicit path > platform rule > folder of the executable
    std::string data = info.game_data_path;
    if (data.empty()) data = root_from_platform(NUE_ROOT_DATA, info);
    if (data.empty()) data = os_executable_dir();
    add_mount("data", data, NUE_MOUNT_READ_ONLY, false);

    std::string user = !info.user_data_path.empty() ? info.user_data_path : root_from_platform(NUE_ROOT_USER, info);
    if (user.empty()) user = generic_user_dir(info);
    // Portable mode: an explicit user_data_path wins over the platform's rules for every writable root, so a whole install can live in one folder
    // (the platform layer is not even asked; it would otherwise answer its own cache/settings/temp folders).
    const bool portable = !info.user_data_path.empty();
    std::string cache = portable ? std::string() : root_from_platform(NUE_ROOT_CACHE, info);
    if (cache.empty()) cache = native_join(user, "cache");
    std::string settings = portable ? std::string() : root_from_platform(NUE_ROOT_SETTINGS, info);
    if (settings.empty()) settings = native_join(user, "settings");
    std::string temp = portable ? std::string() : root_from_platform(NUE_ROOT_TEMP, info);
    // Scratch space is cleared at start, so two processes must never share one: portable mode keeps it below the explicit user folder, otherwise
    // it is a per-process folder in the system temp directory, removed again at shutdown.
    if (temp.empty()) {
        if (!info.user_data_path.empty()) temp = native_join(user, "temp");
        else { temp = native_join(os_temp_dir(), "nue-" + info.org_name + "-" + info.app_id + "-" + std::to_string(os_process_id())); V().owned_temp = temp; }
    }

    // documents (read-only, never created): the user's own Documents folder, e.g. where a port keeps per-game folders. Environment override > platform layer > the OS rule.
    // Deterministic runs (tests) get it only through NUE_DOCUMENTS_DIR so they do not depend on the machine.
    {
        std::string docs = os_getenv("NUE_DOCUMENTS_DIR");
        if (docs.empty() && !(info.flags & NUE_INIT_DETERMINISTIC)) {
            docs = root_from_platform(NUE_ROOT_DOCUMENTS, info);
            if (docs.empty()) docs = os_documents_dir();
        }
        nue_stat st;
        if (!docs.empty() && os_stat_path(docs, &st) && st.kind == NUE_ENTRY_DIRECTORY) add_mount("documents", docs, NUE_MOUNT_READ_ONLY, false);
    }

    add_mount("user", user, NUE_MOUNT_CREATE_DIRECTORY, false);
    add_mount("cache", cache, NUE_MOUNT_CREATE_DIRECTORY, false);
    add_mount("settings", settings, NUE_MOUNT_CREATE_DIRECTORY, false);
    os_remove_dir_tree(temp);   // scratch space starts empty (this folder is private to the app)
    add_mount("temp", temp, NUE_MOUNT_CREATE_DIRECTORY, false);
    for (const std::string& d : {user, cache, settings, temp}) os_make_dirs(d);
}

void vfs_shutdown() {
    VfsState& v = V();
    // Everything that may run a provider's code is destroyed outside the locks. The mounts go first: a provider without open files then closes the files
    // it holds itself, and they are not reported as leaks.
    std::map<std::string, std::vector<Mount>> roots;
    { std::lock_guard<std::mutex> lock(v.mutex); roots.swap(v.roots); }
    roots.clear();
    size_t open_files = 0;
    std::vector<std::shared_ptr<FileObj>> files;
    {
        std::lock_guard<std::mutex> lock(v.files_mutex);
        files.swap(v.files);
        v.generations.clear(); v.free_slots.clear();
    }
    for (auto& f : files) if (f) { ++open_files; f.reset(); }
    if (open_files) NUE_LOGW("storage", "%zu file handle(s) were still open at shutdown and were closed", open_files);
    size_t open_maps = 0;
    {
        std::lock_guard<std::mutex> lock(v.maps_mutex);
        for (auto& m : v.maps) {
            ++open_maps;
            if (m.second.heap_copy) nue_free(const_cast<void*>(m.first)); else os_file_unmap(m.second.mapping);
        }
        v.maps.clear();
    }
    if (open_maps) NUE_LOGW("storage", "%zu file mapping(s) were still alive at shutdown and were released", open_maps);
    std::string owned;
    {
        std::lock_guard<std::mutex> lock(v.mutex);
        v.dir_cache.clear();
        owned.swap(v.owned_temp);
    }
    if (!owned.empty()) os_remove_dir_tree(owned);
}

}  // namespace nuei

using namespace nuei;

extern "C" {

NUE_API nue_result NUE_CALL nue_vfs_mount(const nue_mount_desc* desc) {
    if (!desc || !desc->root || !desc->native_path) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_vfs_mount: root and native_path are required");
    if (!valid_root_name(desc->root)) return fail(NUE_ERR_INVALID_ARGUMENT, "invalid root name '%s' (letters, digits, '_' and '-' only)", desc->root);
    if (desc->flags & NUE_MOUNT_CREATE_DIRECTORY) { if (!os_make_dirs(desc->native_path)) return fail(NUE_ERR_IO, "cannot create '%s'", desc->native_path); }
    add_mount(desc->root, desc->native_path, desc->flags, !(desc->flags & NUE_MOUNT_APPEND));
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_vfs_mount_provider(const char* root, const char* name, const nue_vfs_provider_ops* ops, void* userdata, nue_mount_flags flags) {
    if (!root || !name || !*name || !ops) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_vfs_mount_provider: root, name and ops are required");
    if (!valid_root_name(root)) return fail(NUE_ERR_INVALID_ARGUMENT, "invalid root name '%s' (letters, digits, '_' and '-' only)", root);
    nue_vfs_provider_ops copy{};
    std::memcpy(&copy, ops, ops->struct_size < sizeof(copy) ? ops->struct_size : sizeof(copy));
    if (!copy.stat || !copy.open || !copy.read_at || !copy.close || !copy.list) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_vfs_mount_provider: only release may be missing");
    Mount m;
    m.native = name;
    std::replace(m.native.begin(), m.native.end(), '\\', '/');   // as nue_vfs_unmount does with what it gets
    m.flags = NUE_MOUNT_READ_ONLY;
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.mutex);
    auto& list = v.roots[lower_ascii(root)];
    for (const Mount& o : list) if (o.native == m.native) return fail(NUE_ERR_ALREADY_EXISTS, "root '%s' already has a mount '%s'", root, name);
    m.provider = std::make_shared<Provider>();
    m.provider->name = name;
    m.provider->userdata = userdata;
    m.provider->ops = copy;
    if (flags & NUE_MOUNT_APPEND) list.push_back(std::move(m)); else list.insert(list.begin(), std::move(m));
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_vfs_unmount(const char* root, const char* native_path) {
    if (!root) return NUE_ERR_INVALID_ARGUMENT;
    VfsState& v = V();
    std::vector<Mount> gone;   // destroyed after the lock: a provider's release may call NUE
    std::lock_guard<std::mutex> lock(v.mutex);
    auto it = v.roots.find(lower_ascii(root));
    if (it == v.roots.end()) return NUE_ERR_NOT_FOUND;
    if (!native_path) { gone.swap(it->second); v.roots.erase(it); return NUE_OK; }
    std::string clean = native_path;
    std::replace(clean.begin(), clean.end(), '\\', '/');
    auto& list = it->second;
    size_t before = list.size();
    for (const Mount& m : list) if (m.native == clean) gone.push_back(m);
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Mount& m) { return m.native == clean; }), list.end());
    if (list.empty()) v.roots.erase(it);
    return list.size() < before || v.roots.find(lower_ascii(root)) == v.roots.end() ? NUE_OK : NUE_ERR_NOT_FOUND;
}

NUE_API nue_bool NUE_CALL nue_vfs_has_root(const char* root) {
    if (!root) return NUE_FALSE;
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.mutex);
    return v.roots.count(lower_ascii(root)) ? NUE_TRUE : NUE_FALSE;
}

NUE_API nue_result NUE_CALL nue_vfs_get_root_path(const char* root, char* buffer, size_t capacity, size_t* out_size) {
    if (!root) return NUE_ERR_INVALID_ARGUMENT;
    std::string p;
    {
        VfsState& v = V();
        std::lock_guard<std::mutex> lock(v.mutex);
        auto it = v.roots.find(lower_ascii(root));
        if (it == v.roots.end() || it->second.empty()) return fail(NUE_ERR_NOT_FOUND, "unknown storage root '%s'", root);
        for (const Mount& m : it->second) if (!m.provider) { p = m.native; break; }
        if (p.empty()) return fail(NUE_ERR_UNSUPPORTED, "storage root '%s' has no directory, only providers", root);
    }
    return copy_out_string(p, buffer, capacity, out_size);
}

NUE_API nue_result NUE_CALL nue_path_normalize(const char* path, char* buffer, size_t capacity, size_t* out_size) {
    if (!path) return NUE_ERR_INVALID_ARGUMENT;
    std::string root, rel, out;
    std::string p = path;
    if (split_root(p, &root, &rel)) {
        std::string norm;
        if (!normalize_relative(rel, &norm)) return fail(NUE_ERR_ACCESS_DENIED, "path '%s' climbs above its root", path);
        out = root + ":" + norm;
    } else {
        // native path: separators and dot segments only; keep a leading drive/UNC/root prefix intact
        std::string s = p;
        std::replace(s.begin(), s.end(), '\\', '/');
        std::string prefix;
        if (s.size() >= 2 && s[1] == ':') { prefix = s.substr(0, 2); s = s.substr(2); }
        bool absolute = !s.empty() && s[0] == '/';
        std::string norm;
        std::vector<std::string> stack;
        for (const std::string& seg : split_segments(s)) {
            if (seg == ".") continue;
            if (seg == "..") { if (!stack.empty() && stack.back() != "..") stack.pop_back(); else if (!absolute) stack.push_back(".."); continue; }
            stack.push_back(seg);
        }
        for (size_t i = 0; i < stack.size(); ++i) { if (i) norm += '/'; norm += stack[i]; }
        out = prefix + (absolute ? "/" : "") + norm;
    }
    return copy_out_string(out, buffer, capacity, out_size);
}

NUE_API nue_result NUE_CALL nue_vfs_resolve(const char* path, nue_bool for_write, char* buffer, size_t capacity, size_t* out_size) {
    if (!path) return NUE_ERR_INVALID_ARGUMENT;
    std::string out;
    nue_result r = resolve_path(path, for_write != 0, &out);
    if (NUE_FAILED(r)) return r;
    return copy_out_string(out, buffer, capacity, out_size);
}

NUE_API void NUE_CALL nue_vfs_clear_cache(void) { VfsState& v = V(); std::lock_guard<std::mutex> lock(v.mutex); v.dir_cache.clear(); }

// ---- files ----------------------------------------------------------------------------------------------------------------------

NUE_API nue_result NUE_CALL nue_file_open(const char* path, nue_open_flags flags, nue_file* out) {
    if (!path || !out) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_file_open: path and out are required");
    *out = 0;
    if (!(flags & (NUE_OPEN_READ | NUE_OPEN_WRITE | NUE_OPEN_APPEND))) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_file_open: no access flags");
    const bool writing = (flags & (NUE_OPEN_WRITE | NUE_OPEN_APPEND)) != 0;
    Location at;
    nue_result r = (flags & NUE_OPEN_RAW) ? (at.native = path, NUE_OK) : writing ? resolve_path(path, true, &at.native) : locate(path, &at);
    if (NUE_FAILED(r)) return r;
    if (writing && (flags & NUE_OPEN_CREATE)) os_make_parent_dirs(at.native);
    std::shared_ptr<FileObj> f = std::make_shared<FileObj>();
    uint32_t oflags = flags;
    if (flags & NUE_OPEN_APPEND) oflags |= NUE_OPEN_WRITE | NUE_OPEN_CREATE;
    r = open_location(at, oflags, f.get());
    if (NUE_FAILED(r)) return fail(r, "cannot open '%s' (%s)", path, at.provider ? at.provider->name.c_str() : at.native.c_str());
    f->flags = flags;
    if (writing) invalidate_parent_of(at.native);
    VfsState& v = V();
    std::lock_guard<std::mutex> lock(v.files_mutex);
    uint32_t slot;
    if (!v.free_slots.empty()) { slot = v.free_slots.back(); v.free_slots.pop_back(); }
    else {
        if (v.files.size() >= 0xFFFE) return fail(NUE_ERR_OUT_OF_MEMORY, "too many open files (65534)");
        slot = uint32_t(v.files.size());
        v.files.emplace_back();
        v.generations.push_back(0);
    }
    uint16_t gen = uint16_t(v.generations[slot] + 1);
    if (gen == 0) gen = 1;
    v.generations[slot] = gen;
    v.files[slot] = f;
    *out = (uint32_t(gen) << 16) | (slot + 1);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_close(nue_file id) {
    VfsState& v = V();
    std::shared_ptr<FileObj> keep;   // closed outside the lock, when the last in-flight operation drops its reference
    {
        std::lock_guard<std::mutex> lock(v.files_mutex);
        uint32_t idx = id & 0xFFFFu;
        if (idx == 0 || idx > v.files.size() || v.generations[idx - 1] != (id >> 16) || !v.files[idx - 1]) return NUE_ERR_INVALID_HANDLE;
        keep = std::move(v.files[idx - 1]);
        v.files[idx - 1].reset();
        v.generations[idx - 1] = uint16_t(v.generations[idx - 1] + 1 == 0 ? 1 : v.generations[idx - 1] + 1);   // invalidate stale ids at once
        v.free_slots.push_back(idx - 1);
    }
    return NUE_OK;
}

#define GET_FILE(var, id) \
    std::shared_ptr<FileObj> var = file_from_id(id); \
    if (!var) return fail(NUE_ERR_INVALID_HANDLE, "invalid file handle %u", (unsigned)(id))

NUE_API nue_result NUE_CALL nue_file_read_at(nue_file id, uint64_t offset, void* buffer, size_t size, size_t* out_read) {
    GET_FILE(f, id);
    if (!(f->flags & NUE_OPEN_READ)) return fail(NUE_ERR_ACCESS_DENIED, "file was not opened for reading");
    size_t got = 0;
    nue_result r = f->read_at(offset, buffer, size, &got);
    if (out_read) *out_read = got;
    if (NUE_FAILED(r)) return r;
    if (got == 0 && size > 0) return NUE_ERR_END_OF_DATA;
    return got < size ? NUE_OK_PARTIAL : NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_read(nue_file id, void* buffer, size_t size, size_t* out_read) {
    GET_FILE(f, id);
    std::lock_guard<std::mutex> lock(f->pos_mutex);
    size_t got = 0;
    if (!(f->flags & NUE_OPEN_READ)) return fail(NUE_ERR_ACCESS_DENIED, "file was not opened for reading");
    nue_result r = f->read_at(f->pos, buffer, size, &got);
    f->pos += got;
    if (out_read) *out_read = got;
    if (NUE_FAILED(r)) return r;
    if (got == 0 && size > 0) return NUE_ERR_END_OF_DATA;
    return got < size ? NUE_OK_PARTIAL : NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_write_at(nue_file id, uint64_t offset, const void* data, size_t size, size_t* out_written) {
    GET_FILE(f, id);
    if (!(f->flags & (NUE_OPEN_WRITE | NUE_OPEN_APPEND))) return fail(NUE_ERR_ACCESS_DENIED, "file was not opened for writing");
    size_t put = 0;
    nue_result r = os_file_write_at(f->handle, offset, data, size, &put);
    if (out_written) *out_written = put;
    return r;
}

NUE_API nue_result NUE_CALL nue_file_write(nue_file id, const void* data, size_t size, size_t* out_written) {
    GET_FILE(f, id);
    if (!(f->flags & (NUE_OPEN_WRITE | NUE_OPEN_APPEND))) return fail(NUE_ERR_ACCESS_DENIED, "file was not opened for writing");
    std::lock_guard<std::mutex> lock(f->pos_mutex);
    if (f->flags & NUE_OPEN_APPEND) { uint64_t sz = 0; nue_result sr = os_file_size(f->handle, &sz); if (NUE_FAILED(sr)) return sr; f->pos = sz; }
    size_t put = 0;
    nue_result r = os_file_write_at(f->handle, f->pos, data, size, &put);
    f->pos += put;
    if (out_written) *out_written = put;
    return r;
}

NUE_API nue_result NUE_CALL nue_file_seek(nue_file id, int64_t offset, nue_seek_origin origin, uint64_t* out_pos) {
    GET_FILE(f, id);
    std::lock_guard<std::mutex> lock(f->pos_mutex);
    int64_t base = 0;
    if (origin == NUE_SEEK_CUR) base = int64_t(f->pos);
    else if (origin == NUE_SEEK_END) { uint64_t sz = 0; nue_result r = f->size(&sz); if (NUE_FAILED(r)) return r; base = int64_t(sz); }
    else if (origin != NUE_SEEK_SET) return NUE_ERR_INVALID_ARGUMENT;
    int64_t target = base + offset;
    if (target < 0) return fail(NUE_ERR_INVALID_ARGUMENT, "seek before the start of the file");
    f->pos = uint64_t(target);
    if (out_pos) *out_pos = f->pos;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_tell(nue_file id, uint64_t* out_pos) {
    GET_FILE(f, id);
    std::lock_guard<std::mutex> lock(f->pos_mutex);
    if (out_pos) *out_pos = f->pos;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_size(nue_file id, uint64_t* out_size) {
    GET_FILE(f, id);
    uint64_t sz = 0;
    nue_result r = f->size(&sz);
    if (out_size) *out_size = sz;
    return r;
}

NUE_API nue_result NUE_CALL nue_file_set_size(nue_file id, uint64_t size) {
    GET_FILE(f, id);
    if (!(f->flags & (NUE_OPEN_WRITE | NUE_OPEN_APPEND))) return fail(NUE_ERR_ACCESS_DENIED, "file was not opened for writing");
    return os_file_set_size(f->handle, size);
}

NUE_API nue_result NUE_CALL nue_file_flush(nue_file id) { GET_FILE(f, id); (void)f; return NUE_OK; }   // no user space buffering
NUE_API nue_result NUE_CALL nue_file_sync(nue_file id) { GET_FILE(f, id); return f->provider ? NUE_OK : os_file_sync(f->handle); }

NUE_API nue_result NUE_CALL nue_file_get_native_path(nue_file id, char* buffer, size_t capacity, size_t* out_size) {
    GET_FILE(f, id);
    if (f->provider) return fail(NUE_ERR_UNSUPPORTED, "the file is inside '%s' and has no native path", f->provider->name.c_str());
    return copy_out_string(f->native_path, buffer, capacity, out_size);
}

NUE_API nue_result NUE_CALL nue_file_load(const char* path, void** out_data, size_t* out_size) {
    if (!path || !out_data) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_file_load: path and out_data are required");
    *out_data = nullptr;
    if (out_size) *out_size = 0;
    nue_file f = 0;
    nue_result r = nue_file_open(path, NUE_OPEN_READ | NUE_OPEN_SEQUENTIAL, &f);
    if (NUE_FAILED(r)) return r;
    uint64_t sz = 0;
    r = nue_file_size(f, &sz);
    if (NUE_FAILED(r) || sz > (uint64_t)SIZE_MAX - 1 || (sizeof(size_t) == 4 && sz > 0x7FFFFFF0u)) { nue_file_close(f); return NUE_FAILED(r) ? r : fail(NUE_ERR_OUT_OF_MEMORY, "'%s' is too large to load", path); }
    uint8_t* mem = static_cast<uint8_t*>(nue_alloc(size_t(sz) + 1, 16));
    if (!mem) { nue_file_close(f); return NUE_ERR_OUT_OF_MEMORY; }
    size_t got = 0;
    r = sz ? nue_file_read_at(f, 0, mem, size_t(sz), &got) : NUE_OK;
    nue_file_close(f);
    if (NUE_FAILED(r) || got != sz) { nue_free(mem); return NUE_FAILED(r) ? r : fail(NUE_ERR_IO, "'%s' changed while it was being read", path); }
    mem[sz] = 0;
    *out_data = mem;
    if (out_size) *out_size = size_t(sz);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_save(const char* path, const void* data, size_t size) {
    if (!path || (!data && size)) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_file_save: bad arguments");
    std::string native;
    nue_result r = resolve_path(path, true, &native);
    if (NUE_FAILED(r)) return r;
    os_make_parent_dirs(native);
    std::string tmp = native + ".nuetmp";
    OsHandle h = kBadOsHandle;
    r = os_file_open(tmp, NUE_OPEN_WRITE | NUE_OPEN_CREATE | NUE_OPEN_TRUNCATE, &h);
    if (NUE_FAILED(r)) return fail(r, "cannot create '%s'", tmp.c_str());
    size_t put = 0;
    r = size ? os_file_write_at(h, 0, data, size, &put) : NUE_OK;
    if (NUE_SUCCEEDED(r)) r = os_file_sync(h);
    os_file_close(h);
    if (NUE_FAILED(r) || put != size) { os_remove_file(tmp); return NUE_FAILED(r) ? fail(r, "writing '%s' failed", path) : NUE_ERR_IO; }
    if (!os_rename_file(tmp, native)) { os_remove_file(tmp); return fail(NUE_ERR_IO, "cannot replace '%s'", native.c_str()); }
    invalidate_parent_of(native);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_map(nue_file id, uint64_t offset, size_t size, nue_file_map_info* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    GET_FILE(f, id);
    uint64_t total = 0;
    nue_result r = f->size(&total);
    if (NUE_FAILED(r)) return r;
    if (offset > total) return fail(NUE_ERR_INVALID_ARGUMENT, "map offset beyond the end of the file");
    uint64_t len = size ? size : total - offset;
    if (len > total - offset) return fail(NUE_ERR_INVALID_ARGUMENT, "map range beyond the end of the file");
    if (len > uint64_t(SIZE_MAX) - 1) return fail(NUE_ERR_OUT_OF_MEMORY, "map range does not fit the address space");

    VfsState& v = V();
    VfsState::MapRecord rec;
    const void* data = nullptr;
    bool emulated = false;
    if (len > 0 && !f->provider) {
        r = os_file_map(f->handle, offset, size_t(len), &data, &rec.mapping);
        if (NUE_FAILED(r)) {
            NUE_LOGD("storage", "mmap of %llu bytes failed (%d): falling back to a heap copy", (unsigned long long)len, int(r));
            data = nullptr;
        }
    }
    if (!data) {
        // empty ranges and files the OS refuses to map: a heap copy (always NUL-terminated past the end, like nue_file_load)
        void* mem = nue_alloc(size_t(len) + 1, 64);
        if (!mem) return NUE_ERR_OUT_OF_MEMORY;
        size_t got = 0;
        r = len ? f->read_at(offset, mem, size_t(len), &got) : NUE_OK;
        if (NUE_FAILED(r) || got != len) { nue_free(mem); return NUE_FAILED(r) ? r : NUE_ERR_IO; }
        static_cast<char*>(mem)[len] = 0;
        data = mem;
        rec.heap_copy = true;
        emulated = true;
    }
    {
        std::lock_guard<std::mutex> lock(v.maps_mutex);
        v.maps[data] = rec;
    }
    uint32_t keep = out->struct_size ? out->struct_size : uint32_t(sizeof(*out));
    out->struct_size = keep;
    out->data = data;
    out->size = size_t(len);
    out->emulated = emulated ? NUE_TRUE : NUE_FALSE;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_file_unmap(nue_file, const nue_file_map_info* map) {
    if (!map || !map->data) return NUE_ERR_INVALID_ARGUMENT;
    VfsState& v = V();
    VfsState::MapRecord rec;
    {
        std::lock_guard<std::mutex> lock(v.maps_mutex);
        auto it = v.maps.find(map->data);
        if (it == v.maps.end()) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_file_unmap: this pointer is not a live mapping (already unmapped?)");
        rec = it->second;
        v.maps.erase(it);
    }
    if (rec.heap_copy) nue_free(const_cast<void*>(map->data)); else os_file_unmap(rec.mapping);
    return NUE_OK;
}

// ---- paths and directories -------------------------------------------------------------------------------------------------------

NUE_API nue_bool NUE_CALL nue_vfs_exists(const char* path) {
    nue_stat st;
    NUE_STRUCT_INIT(&st);
    return NUE_SUCCEEDED(nue_vfs_stat(path, &st)) ? NUE_TRUE : NUE_FALSE;
}

NUE_API nue_result NUE_CALL nue_vfs_stat(const char* path, nue_stat* out) {
    if (!path || !out) return NUE_ERR_INVALID_ARGUMENT;
    Location at;
    nue_result r = locate(path, &at);
    if (NUE_FAILED(r)) return r;
    nue_stat st;
    if (NUE_FAILED(stat_location(at, &st))) return fail(NUE_ERR_NOT_FOUND, "'%s' does not exist", path);
    uint32_t keep = out->struct_size ? out->struct_size : uint32_t(sizeof(st));
    std::memcpy(out, &st, keep < sizeof(st) ? keep : sizeof(st));
    out->struct_size = keep;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_vfs_create_directory(const char* path) {
    if (!path) return NUE_ERR_INVALID_ARGUMENT;
    std::string native;
    nue_result r = resolve_path(path, true, &native);
    if (NUE_FAILED(r)) return r;
    if (!os_make_dirs(native)) return fail(NUE_ERR_IO, "cannot create directory '%s'", native.c_str());
    invalidate_parent_of(native);
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_vfs_remove(const char* path) {
    if (!path) return NUE_ERR_INVALID_ARGUMENT;
    std::string native;
    nue_result r = resolve_path(path, true, &native);
    if (NUE_FAILED(r)) return r;
    nue_stat st;
    if (!os_stat_path(native, &st)) return fail(NUE_ERR_NOT_FOUND, "'%s' does not exist", path);
    bool ok = st.kind == NUE_ENTRY_DIRECTORY ? os_remove_dir(native) : os_remove_file(native);
    invalidate_parent_of(native);
    return ok ? NUE_OK : fail(NUE_ERR_IO, "cannot remove '%s' (is a directory empty?)", path);
}

NUE_API nue_result NUE_CALL nue_vfs_remove_tree(const char* path) {
    if (!path) return NUE_ERR_INVALID_ARGUMENT;
    std::string root, rel;
    if (!split_root(path, &root, &rel)) return fail(NUE_ERR_ACCESS_DENIED, "nue_vfs_remove_tree only works inside the user, cache, temp and settings roots");
    bool allowed = false;
    for (const char* w : kWritableRoots) allowed |= root == w;
    if (!allowed) return fail(NUE_ERR_ACCESS_DENIED, "nue_vfs_remove_tree is not allowed in root '%s'", root.c_str());
    std::string norm;
    if (!normalize_relative(rel, &norm) || norm.empty()) return fail(NUE_ERR_ACCESS_DENIED, "refusing to remove a whole root or a path outside it");
    std::string native;
    nue_result r = resolve_path(path, true, &native);
    if (NUE_FAILED(r)) return r;
    bool ok = os_remove_dir_tree(native);
    nue_vfs_clear_cache();
    return ok ? NUE_OK : fail(NUE_ERR_IO, "cannot remove '%s'", native.c_str());
}

NUE_API nue_result NUE_CALL nue_vfs_rename(const char* from, const char* to) {
    if (!from || !to) return NUE_ERR_INVALID_ARGUMENT;
    std::string r1, rel1, r2, rel2;
    if (split_root(from, &r1, &rel1) != split_root(to, &r2, &rel2) || r1 != r2) return fail(NUE_ERR_INVALID_ARGUMENT, "nue_vfs_rename: both paths must be in the same root");
    std::string a, b;
    nue_result r = resolve_path(from, true, &a);
    if (NUE_FAILED(r)) return r;
    r = resolve_path(to, true, &b);
    if (NUE_FAILED(r)) return r;
    if (!native_exists(a)) return fail(NUE_ERR_NOT_FOUND, "'%s' does not exist in the writable mount", from);
    os_make_parent_dirs(b);
    if (!os_rename_file(a, b)) return fail(NUE_ERR_IO, "cannot rename '%s' to '%s'", from, to);
    invalidate_parent_of(a);
    invalidate_parent_of(b);
    return NUE_OK;
}

static nue_result list_impl(const char* path, const char* pattern, nue_dir_callback cb, void* ud);

NUE_API nue_result NUE_CALL nue_vfs_list(const char* path, nue_dir_callback cb, void* ud) { return list_impl(path, nullptr, cb, ud); }
NUE_API nue_result NUE_CALL nue_vfs_glob(const char* path, const char* pattern, nue_dir_callback cb, void* ud) {
    if (!pattern) return NUE_ERR_INVALID_ARGUMENT;
    return list_impl(path, pattern, cb, ud);
}

static bool wildcard_match(const std::string& pat, size_t pi, const std::string& s, size_t si) {
    while (pi < pat.size()) {
        if (pat[pi] == '*') {
            while (pi < pat.size() && pat[pi] == '*') ++pi;
            if (pi == pat.size()) return true;
            for (size_t k = si; k <= s.size(); ++k) if (wildcard_match(pat, pi, s, k)) return true;
            return false;
        }
        if (si >= s.size()) return false;
        if (pat[pi] != '?' && pat[pi] != s[si]) return false;
        ++pi; ++si;
    }
    return si == s.size();
}

static nue_result list_impl(const char* path, const char* pattern, nue_dir_callback cb, void* ud) {
    if (!path || !cb) return NUE_ERR_INVALID_ARGUMENT;
    std::string root, rel;
    std::vector<Location> dirs;
    if (split_root(path, &root, &rel)) {
        std::string norm;
        std::vector<Mount> mounts;
        if (nue_result r = mounts_of(path, root, rel, &mounts, &norm); NUE_FAILED(r)) return r;
        for (const Mount& m : mounts) {
            Location at;
            nue_stat st;
            if (m.provider) {
                if (NUE_FAILED(provider_stat(*m.provider, norm, &st)) || st.kind != NUE_ENTRY_DIRECTORY) continue;
                at.provider = m.provider;
                at.rel = norm;
            } else if (!resolve_in_mount(m, norm, true, &at.native) || !native_is_dir(at.native)) continue;
            dirs.push_back(std::move(at));
        }
        if (dirs.empty()) return fail(NUE_ERR_NOT_FOUND, "directory '%s' does not exist", path);
    } else {
        if (!native_is_dir(path)) return fail(NUE_ERR_NOT_FOUND, "directory '%s' does not exist", path);
        dirs.emplace_back();
        dirs.back().native = path;
    }
    std::map<std::string, OsDirEntry> merged;   // folded name -> entry; first mount wins
    for (const Location& d : dirs) {
        std::vector<OsDirEntry> entries;
        if (d.provider) d.provider->ops.list(d.provider->userdata, d.rel.c_str(), [](void* p, const nue_dir_entry* e) -> nue_bool {
            OsDirEntry o;
            o.name = e->name;
            o.kind = e->kind;
            o.size = e->size;
            o.modified_unix_ms = e->modified_unix_ms;
            static_cast<std::vector<OsDirEntry>*>(p)->push_back(std::move(o));
            return NUE_TRUE;
        }, &entries);
        else os_list_dir(d.native, &entries);
        for (OsDirEntry& e : entries) merged.emplace(fold_case_utf8(e.name), std::move(e));
    }
    const std::string pat = pattern ? fold_case_utf8(pattern) : std::string();
    for (auto& kv : merged) {
        if (pattern && !wildcard_match(pat, 0, kv.first, 0)) continue;
        nue_dir_entry de;
        NUE_STRUCT_INIT(&de);
        de.name = kv.second.name.c_str();
        de.kind = kv.second.kind;
        de.size = kv.second.size;
        de.modified_unix_ms = kv.second.modified_unix_ms;
        if (!cb(ud, &de)) break;
    }
    return NUE_OK;
}

}  // extern "C"
