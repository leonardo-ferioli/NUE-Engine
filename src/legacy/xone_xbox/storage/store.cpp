#include "storage/store.hpp"
#include "nue_legacy/xone/winrt.hpp"

#include "nue/core.h"
#include "nue/memory.h"
#include "nue/storage.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace nue::legacy::xone::xbox::storage {
namespace {
constexpr const char* kHeader = "nue connected storage 1";
constexpr const char* kIndex = "index";

// A name on one line, and back: every UTF-16 unit that is not a plain printable letter is %XXXX, so any name the title chooses returns as it was.
std::string escaped(const std::u16string& s) {
    std::string out;
    for (const char16_t ch : s) {
        if (ch >= 0x20 && ch < 0x7F && ch != '%') out += char(ch);
        else { char t[8]; std::snprintf(t, sizeof t, "%%%04X", unsigned(ch)); out += t; }
    }
    return out;
}
std::optional<std::u16string> unescaped(std::string_view s) {
    std::u16string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') { out += char16_t(uint8_t(s[i])); continue; }
        if (i + 5 > s.size()) return std::nullopt;
        const std::string digits(s.substr(i + 1, 4));
        char* end = nullptr;
        out += char16_t(std::strtoul(digits.c_str(), &end, 16));
        if (*end) return std::nullopt;
        i += 4;
    }
    return out;
}
std::vector<std::string> names(const std::string& folder, nue_entry_kind kind) {
    struct Found { std::vector<std::string> names; nue_entry_kind kind; } found{{}, kind};
    nue_vfs_list(folder.c_str(), [](void* p, const nue_dir_entry* e) -> nue_bool { auto& f = *static_cast<Found*>(p); if (e->kind == f.kind) f.names.push_back(e->name); return NUE_TRUE; }, &found);
    return std::move(found.names);
}
bool number(std::string_view s) { return !s.empty() && s.size() < 10 && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }
}  // namespace

uint64_t Store::Index::bytes() const { uint64_t n = 0; for (const auto& [name, b] : blobs) n += b.bytes; return n; }

// A folder that a person recognises, and that two names never share: letters and digits of the name, and a hash of the whole.
std::string Store::folder(const std::u16string& container) const {
    std::string shown;
    uint64_t hash = 0xCBF29CE484222325ull;
    for (const char16_t ch : container) {
        hash = (hash ^ ch) * 0x100000001B3ull;
        if (shown.size() < 40) shown += (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ? char(ch) : '_';
    }
    char tail[24];
    std::snprintf(tail, sizeof tail, "-%016llx", static_cast<unsigned long long>(hash));
    return root_ + shown + tail + "/";
}

std::optional<Store::Index> Store::load(const std::string& folder) {
    void* data = nullptr;
    size_t size = 0;
    if (NUE_FAILED(nue_file_load((folder + kIndex).c_str(), &data, &size))) return std::nullopt;
    const std::string text(static_cast<const char*>(data), size);
    nue_free(data);
    Index index;
    size_t at = 0, line_number = 0;
    while (at < text.size()) {
        const size_t end = text.find('\n', at);
        if (end == std::string::npos) return std::nullopt;                      // cut short: not one of ours
        const std::string_view line = std::string_view(text).substr(at, end - at);
        at = end + 1;
        if (line_number++ == 0) { if (line != kHeader) return std::nullopt; continue; }
        if (line_number == 2) { auto n = unescaped(line); if (!n) return std::nullopt; index.name = *n; continue; }
        const size_t a = line.find(' '), b = a == line.npos ? a : line.find(' ', a + 1);
        if (b == line.npos || !number(line.substr(0, a))) return std::nullopt;
        auto n = unescaped(line.substr(b + 1));
        if (!n) return std::nullopt;
        index.blobs[*n] = {std::string(line.substr(0, a)), std::strtoull(std::string(line.substr(a + 1, b - a - 1)).c_str(), nullptr, 10)};
    }
    return line_number >= 2 ? std::optional(std::move(index)) : std::nullopt;
}

std::vector<Store::Index> Store::all() const {
    std::vector<Index> found;
    for (const std::string& n : names(root_, NUE_ENTRY_DIRECTORY)) if (auto i = load(root_ + n + "/")) found.push_back(std::move(*i));
    return found;
}

Result Store::update(const std::u16string& container, const std::vector<Update>& updates) {
    const std::string dir = folder(container);
    Index index = load(dir).value_or(Index{container, {}});
    const uint64_t before = index.bytes();
    const std::vector<std::string> there = names(dir, NUE_ENTRY_FILE);
    unsigned next = 0;
    for (const std::string& n : there) if (number(n)) next = std::max(next, unsigned(std::strtoul(n.c_str(), nullptr, 10)) + 1);
    std::vector<std::pair<std::string, const Bytes*>> files;
    for (const Update& u : updates) {
        if (!u.bytes) { index.blobs.erase(u.name); continue; }
        files.emplace_back(std::to_string(next++), &*u.bytes);
        index.blobs[u.name] = {files.back().first, u.bytes->size()};
    }
    if (index.bytes() > before && index.bytes() - before > room()) return Result::NoRoom;
    if (NUE_FAILED(nue_vfs_create_directory(dir.c_str()))) return Result::Failed;
    const auto undo = [&] { for (const auto& [n, bytes] : files) nue_vfs_remove((dir + n).c_str()); return Result::Failed; };
    for (const auto& [n, bytes] : files) if (NUE_FAILED(nue_file_save((dir + n).c_str(), bytes->data(), bytes->size()))) return undo();
    std::string text = std::string(kHeader) + "\n" + escaped(container) + "\n";
    std::set<std::string> used;
    for (const auto& [name, b] : index.blobs) { text += b.file + " " + std::to_string(b.bytes) + " " + escaped(name) + "\n"; used.insert(b.file); }
    if (NUE_FAILED(nue_file_save((dir + kIndex).c_str(), text.data(), text.size()))) return undo();
    for (const std::string& n : there) if (number(n) && !used.count(n)) nue_vfs_remove((dir + n).c_str());
    return Result::Ok;
}

Result Store::read(const std::u16string& container, const std::u16string& blob, Bytes& out) const {
    const std::string dir = folder(container);
    const auto index = load(dir);
    if (!index) return Result::NotFound;
    const auto it = index->blobs.find(blob);
    if (it == index->blobs.end()) return Result::NotFound;
    void* data = nullptr;
    size_t size = 0;
    if (NUE_FAILED(nue_file_load((dir + it->second.file).c_str(), &data, &size))) return Result::Failed;
    out.assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
    nue_free(data);
    return size == it->second.bytes ? Result::Ok : Result::Failed;
}

Result Store::remove(const std::u16string& container) {
    const std::string dir = folder(container);
    if (!load(dir)) return Result::Ok;                                          // nothing, or not ours
    if (NUE_FAILED(nue_vfs_remove((dir + kIndex).c_str()))) return Result::Failed;   // without it the container is not there
    for (const std::string& n : names(dir, NUE_ENTRY_FILE)) if (number(n)) nue_vfs_remove((dir + n).c_str());
    nue_vfs_remove(dir.c_str());
    return Result::Ok;
}

std::vector<ContainerSize> Store::list(const std::u16string& prefix) const {
    std::vector<ContainerSize> found;
    for (const Index& i : all()) if (i.name.compare(0, prefix.size(), prefix) == 0) found.push_back({i.name, i.bytes()});
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return found;
}

uint64_t Store::room() const {
    uint64_t used = 0;
    for (const Index& i : all()) used += i.bytes();
    return used < quota_ ? quota_ - used : 0;
}

}  // namespace nue::legacy::xone::xbox::storage
