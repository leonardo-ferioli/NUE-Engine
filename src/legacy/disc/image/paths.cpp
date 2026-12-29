#include "image/paths.hpp"

#include "nue/storage.h"

#include <algorithm>

namespace nue::legacy::disc {
namespace {

#if defined(_WIN32)
constexpr const char* kSeparators = "/\\:";
#else
constexpr const char* kSeparators = "/:";                          // the colon is for the roots of the virtual file system
#endif

size_t name_begins(const std::string& path) {
    const size_t at = path.find_last_of(kSeparators);
    return at == std::string::npos ? 0 : at + 1;
}

size_t extension_begins(const std::string& path) {
    const size_t dot = path.rfind('.');
    return dot == std::string::npos || dot <= name_begins(path) ? path.size() : dot;             // a name that begins with a dot has no extension
}

}  // namespace

std::string upper(std::string text) {
    for (char& c : text) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return text;
}

std::string folder_of(const std::string& path) { return path.substr(0, name_begins(path)); }
std::string name_of(const std::string& path) { return path.substr(name_begins(path)); }

std::string extension_of(const std::string& path) {
    std::string extension = path.substr(extension_begins(path));
    for (char& c : extension) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return extension;
}

std::string with_extension(const std::string& path, const std::string& extension) { return path.substr(0, extension_begins(path)) + extension; }

bool file_exists(const std::string& path) {
    nue_stat stat;
    NUE_STRUCT_INIT(&stat);
    return NUE_SUCCEEDED(nue_vfs_stat(path.c_str(), &stat)) && stat.kind == NUE_ENTRY_FILE;
}

std::string find_beside(const std::string& folder, const std::string& name) {
    if (name.empty()) return {};
    if (std::string exact = folder + name; file_exists(exact)) return exact;
    struct Search { std::string wanted, found; } search{upper(name), {}};
    const auto look = [](void* data, const nue_dir_entry* entry) -> nue_bool {
        Search& s = *static_cast<Search*>(data);
        if (entry->kind != NUE_ENTRY_FILE || upper(entry->name) != s.wanted) return NUE_TRUE;
        s.found = entry->name;
        return NUE_FALSE;
    };
    if (NUE_FAILED(nue_vfs_list(folder.empty() ? "." : folder.c_str(), look, &search)) || search.found.empty()) return {};
    return folder + search.found;
}

}  // namespace nue::legacy::disc
