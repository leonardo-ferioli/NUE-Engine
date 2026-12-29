#include "io/marks.hpp"

#include "nue/memory.h"

#include <cstdio>
#include <cstdlib>

namespace nue::legacy::xbox::system::io {
namespace {
// How far apart two answers of the host for the same date may be. NUE's is reckoned from what the time is now, so it moves by a millisecond from one question to the next, and a folder
// that was on a memory stick has its dates in steps of two seconds.
constexpr int64_t kSameDate = 2000;

std::string file_of(const Volume& v) { return v.folder + " marks.txt"; }

// Five numbers in hexadecimal and a path; or `volume` and its serial number.
void read_line(Marks& marks, const std::string& line) {
    if (line.starts_with("volume ")) { marks.serial = uint32_t(std::strtoul(line.c_str() + 7, nullptr, 16)); return; }
    const char* at = line.c_str();
    uint64_t n[5];
    for (uint64_t& value : n) {
        char* end = nullptr;
        value = std::strtoull(at, &end, 16);
        if (end == at || *end != ' ') return;
        at = end + 1;
    }
    std::string path;
    if (latin1(at, path) && !path.empty() && path[0] == '\\') marks.files[Objects::key(path)] = {uint32_t(n[0]) & kKeptAttributes, int64_t(n[1]), int64_t(n[2]), int64_t(n[3]), int64_t(n[4])};
}
bool inside(std::string_view path, std::string_view directory) { return path.size() > directory.size() && path.starts_with(directory) && path[directory.size()] == '\\'; }
}  // namespace

Marks& marks_of(Volume& v) {
    if (v.marks) return *v.marks;
    v.marks = std::make_shared<Marks>();
    void* data = nullptr;
    size_t size = 0;
    if (NUE_FAILED(nue_file_load(file_of(v).c_str(), &data, &size))) return *v.marks;
    const std::string text(static_cast<const char*>(data), size);
    nue_free(data);
    for (size_t begin = 0; begin < text.size();) {
        size_t end = text.find('\n', begin);
        if (end == std::string::npos) end = text.size();
        read_line(*v.marks, text.substr(begin, end - begin));
        begin = end + 1;
    }
    return *v.marks;
}
void save_marks(Volume& v) {
    const Marks& marks = marks_of(v);
    std::string text;
    char line[128];
    if (marks.serial) { std::snprintf(line, sizeof(line), "volume %08X\n", unsigned(marks.serial)); text += line; }
    for (const auto& [path, m] : marks.files) {
        std::snprintf(line, sizeof(line), "%X %llX %llX %llX %llX ", unsigned(m.attributes), static_cast<unsigned long long>(m.creation), static_cast<unsigned long long>(m.access),
                      static_cast<unsigned long long>(m.write), static_cast<unsigned long long>(m.host_ms));
        text += line + utf8(path) + '\n';
    }
    const std::string file = file_of(v);
    if (const size_t slash = file.rfind('/'); slash != std::string::npos) nue_vfs_create_directory(file.substr(0, slash).c_str());
    nue_file_save(file.c_str(), text.data(), text.size());
}

const Mark* mark_of(Volume& v, std::string_view path, bool directory, int64_t host_ms) {
    if (v.kind != Volume::Kind::Fatx) return nullptr;
    const std::map<std::string, Mark>& files = marks_of(v).files;
    const auto m = files.find(Objects::key(path));
    return m != files.end() && (directory || std::llabs(m->second.host_ms - host_ms) <= kSameDate) ? &m->second : nullptr;     // a directory's date on the host moves with what is in it
}
void keep_mark(Node& node) {
    Volume& v = *node.volume;
    nue_stat s;
    NUE_STRUCT_INIT(&s);
    if (NUE_FAILED(nue_vfs_stat(host_path(v, node.path).c_str(), &s))) return;
    marks_of(v).files[Objects::key(node.path)] = {node.attributes & kKeptAttributes, node.creation, node.access, node.write, s.modified_unix_ms};
    save_marks(v);
}
void drop_marks(Volume& v, std::string_view path) {
    const std::string key = Objects::key(path);
    if (!std::erase_if(marks_of(v).files, [&](const auto& m) { return m.first == key || inside(m.first, key); })) return;
    save_marks(v);
}
void move_marks(Volume& v, std::string_view from, std::string_view to) {
    const std::string key = Objects::key(from), target = Objects::key(to);
    std::map<std::string, Mark>& files = marks_of(v).files;
    std::map<std::string, Mark> moved;
    for (auto m = files.begin(); m != files.end();) {
        if (m->first != key && !inside(m->first, key)) { ++m; continue; }
        moved[target + m->first.substr(key.size())] = m->second;
        m = files.erase(m);
    }
    if (moved.empty()) return;
    for (auto& [path, m] : moved) files[path] = m;
    save_marks(v);
}

}  // namespace nue::legacy::xbox::system::io
