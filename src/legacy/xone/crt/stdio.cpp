// FILE: buffered files over the layer's own file functions, with the text mode of Windows (CR LF in the file, LF in the program, Ctrl-Z ends).
#include "crt/crt.hpp"
#include "kernel/api.hpp"

#include <iterator>
#include <mutex>
#include <vector>

namespace nue::legacy::xone::crt {
namespace {

struct Stream {
    std::recursive_mutex mutex;
    kernel::Handle file = 0;                                    // 0: standard output or error, which go to the log by lines
    bool text = true, reads = false, writes = false, append = false, ended = false, failed = false;
    std::vector<uint8_t> in; size_t at = 0;                     // read and not yet used: in[at...]
    std::vector<uint8_t> out;
};
struct alignas(8) File { Stream* stream; uint8_t unused[40]; };                  // the size the library's has: __iob_func gives an array
static_assert(sizeof(File) == 48);
constexpr size_t kBuffer = 16384;

File* standard() {
    static File files[3] = {{new Stream, {}}, {new Stream, {}}, {new Stream, {}}};
    static const bool ready = [] { files[1].stream->writes = files[2].stream->writes = true; return true; }();
    (void)ready;
    return files;
}
int errno_of(uint32_t e) {
    switch (e) {
    case 2: case 3: case 123: case 126: return ENOENT_;
    case 5: case 32: case 33: case 19: return EACCES_;
    case 80: case 183: return EEXIST_;
    case 6: return EBADF_;
    case 8: return ENOMEM_;
    default: return EINVAL_;
    }
}
bool flush(Stream& s) {
    if (s.out.empty()) return true;
    if (!s.file) {
        const size_t n = std::string_view(reinterpret_cast<char*>(s.out.data()), s.out.size()).rfind('\n');
        if (n == std::string_view::npos && s.out.size() < kBuffer) return true;
        const size_t end = n == std::string_view::npos ? s.out.size() : n;
        kernel::OutputDebugStringA(std::string(s.out.begin(), s.out.begin() + std::ptrdiff_t(end)).c_str());
        s.out.erase(s.out.begin(), s.out.begin() + std::ptrdiff_t(std::min(end + 1, s.out.size())));
        return true;
    }
    if (s.append) kernel::SetFilePointerEx(s.file, 0, nullptr, 2);
    uint32_t written = 0;
    const bool good = kernel::WriteFile(s.file, s.out.data(), uint32_t(s.out.size()), &written, nullptr) && written == s.out.size();
    s.out.clear();
    if (!good) { s.failed = true; error() = errno_of(kernel::GetLastError()); }
    return good;
}
void drop_input(Stream& s) {                                    // the file's position goes back to what the program has used
    if (s.at < s.in.size()) kernel::SetFilePointerEx(s.file, -int64_t(s.in.size() - s.at), nullptr, 1);
    s.in.clear(); s.at = 0;
}
bool fill(Stream& s) {
    if (s.at < s.in.size()) return true;
    if (!s.reads || !s.file) { s.failed = true; error() = EBADF_; return false; }
    flush(s);
    s.in.resize(kBuffer); s.at = 0;
    uint32_t n = 0;
    if (!kernel::ReadFile(s.file, s.in.data(), kBuffer, &n, nullptr)) { n = 0; s.failed = true; error() = errno_of(kernel::GetLastError()); }
    s.in.resize(n);
    if (!n && !s.failed) s.ended = true;
    return n != 0;
}
int get(Stream& s) {
    if (!fill(s)) return -1;
    uint8_t b = s.in[s.at++];
    if (!s.text) return b;
    if (b == 0x1A) { --s.at; s.ended = true; return -1; }
    if (b == '\r') {
        if (s.at < s.in.size()) { if (s.in[s.at] == '\n') { ++s.at; b = '\n'; } }
        else if (fill(s)) { if (s.in[s.at] == '\n') { ++s.at; b = '\n'; } }
        else s.ended = false;
    }
    return b;
}
bool put(Stream& s, const void* data, size_t n) {
    if (!s.writes) { s.failed = true; error() = EBADF_; return false; }
    if (s.file) drop_input(s);
    const auto* p = static_cast<const uint8_t*>(data);
    if (!s.text || !s.file) s.out.insert(s.out.end(), p, p + n);
    else for (size_t i = 0; i < n; ++i) { if (p[i] == '\n') s.out.push_back('\r'); s.out.push_back(p[i]); }
    return s.file && s.out.size() < kBuffer ? true : flush(s);
}

File* open(X64Context& c, const char* path, const char* mode, bool exclusive) {
    if (!path || !mode) { invalid_parameter(c, "fopen"); return nullptr; }
    while (*mode == ' ') ++mode;
    auto s = std::make_unique<Stream>();
    uint32_t access, disposition;
    switch (*mode) {
    case 'r': access = 0x80000000; disposition = 3; s->reads = true; break;
    case 'w': access = 0x40000000; disposition = 2; s->writes = true; break;
    case 'a': access = 0x40000000; disposition = 4; s->writes = s->append = true; break;
    default: invalid_parameter(c, "fopen"); return nullptr;
    }
    for (const char* m = mode + 1; *m && *m != ','; ++m) {
        if (*m == '+') { access = 0xC0000000; s->reads = s->writes = true; } else if (*m == 'b') s->text = false;
        else if (*m != 't' && *m != 'c' && *m != 'n' && *m != ' ' && *m != 'S' && *m != 'R' && *m != 'T' && *m != 'D' && *m != 'N') { invalid_parameter(c, "fopen"); return nullptr; }
    }
    const uint32_t share = !exclusive ? 3 : access == 0x80000000 ? 1 : 0;
    s->file = kernel::CreateFileA(path, access, share, nullptr, disposition, 0x80, 0);
    if (s->file == kernel::kInvalidHandle) { error() = errno_of(kernel::GetLastError()); return nullptr; }
    return new File{s.release(), {}};
}
File* fopen_(X64Context& c, const char* path, const char* mode) { return open(c, path, mode, false); }
int fopen_s_(X64Context& c, File** out, const char* path, const char* mode) {
    if (!out) return invalid_parameter(c, "fopen_s"), EINVAL_;
    *out = open(c, path, mode, true);
    return *out ? 0 : error();
}
File* fsopen_(X64Context& c, const char* path, const char* mode, int) { return open(c, path, mode, false); }

#define STREAM(name, bad) if (!f) { invalid_parameter(c, name); return bad; } Stream& s = *f->stream; std::lock_guard lock(s.mutex)
int fclose_(X64Context& c, File* f) {
    if (!f) return invalid_parameter(c, "fclose"), -1;
    bool good;
    { std::lock_guard lock(f->stream->mutex); good = flush(*f->stream); if (f->stream->file) kernel::CloseHandle(f->stream->file); }
    if (f->stream->file) { delete f->stream; delete f; }
    return good ? 0 : -1;
}
int fflush_(X64Context&, File* f) { if (!f) return 0; std::lock_guard lock(f->stream->mutex); return flush(*f->stream) ? 0 : -1; }
uint64_t fwrite_(X64Context& c, const void* data, uint64_t size, uint64_t count, File* f) {
    if (!size || !count) return 0;
    STREAM("fwrite", 0);
    return put(s, data, size_t(size * count)) ? count : 0;
}
uint64_t fread_(X64Context& c, uint8_t* data, uint64_t size, uint64_t count, File* f) {
    if (!size || !count) return 0;
    STREAM("fread", 0);
    const uint64_t total = size * count;
    uint64_t n = 0;
    while (n < total) {
        if (s.text) { const int b = get(s); if (b < 0) break; data[n++] = uint8_t(b); continue; }
        if (!fill(s)) break;
        const uint64_t part = std::min<uint64_t>(total - n, s.in.size() - s.at);
        std::memcpy(data + n, s.in.data() + s.at, size_t(part));
        s.at += size_t(part); n += part;
    }
    return n / size;
}
char* fgets_(X64Context& c, char* out, int size, File* f) {
    if (!out && size) { invalid_parameter(c, "fgets"); return nullptr; }
    if (size <= 0) { if (size) invalid_parameter(c, "fgets"); return nullptr; }
    STREAM("fgets", nullptr);
    int n = 0;
    while (n < size - 1) { const int b = get(s); if (b < 0) { if (!n) return nullptr; break; } out[n++] = char(b); if (b == '\n') break; }
    out[n] = 0;
    return out;
}
int fgetc_(X64Context& c, File* f) { STREAM("fgetc", -1); return get(s); }
int fputc_(X64Context& c, int b, File* f) { STREAM("fputc", -1); const uint8_t v = uint8_t(b); return put(s, &v, 1) ? v : -1; }
int fputs_(X64Context& c, const char* text, File* f) { STREAM("fputs", -1); return put(s, text, std::strlen(text)) ? 0 : -1; }
int fseeki64_(X64Context& c, File* f, int64_t distance, int from) {
    if (from < 0 || from > 2) return invalid_parameter(c, "fseek"), -1;
    STREAM("fseek", -1);
    if (!s.file) return -1;
    flush(s); drop_input(s);
    s.ended = false;
    if (kernel::SetFilePointerEx(s.file, distance, nullptr, uint32_t(from))) return 0;
    error() = EINVAL_;
    return -1;
}
int fseek_(X64Context& c, File* f, int32_t distance, int from) { return fseeki64_(c, f, distance, from); }
int64_t ftelli64_(X64Context& c, File* f) {
    STREAM("ftell", -1);
    if (s.append) flush(s);                                     // what is pending goes to the end, wherever the position is
    int64_t at = 0;
    if (!s.file || !kernel::SetFilePointerEx(s.file, 0, &at, 1)) return -1;
    return at - int64_t(s.in.size() - s.at) + int64_t(s.out.size());
}
int32_t ftell_(X64Context& c, File* f) { return int32_t(ftelli64_(c, f)); }
int feof_(X64Context& c, File* f) { STREAM("feof", 0); return s.ended ? 0x10 : 0; }
int ferror_(X64Context& c, File* f) { STREAM("ferror", 0); return s.failed ? 0x20 : 0; }

int print(X64Context& c, File* f, const char* text, VarArgs args) {
    if (!f || !text) return invalid_parameter(c, "fprintf"), -1;
    bool bad = false;
    const int64_t n = format<char>(nullptr, 0, text, args, &bad);
    if (n < 0) { if (bad) invalid_parameter(c, "fprintf"); return -1; }
    std::string out(size_t(n), '\0');
    format<char>(out.data(), uint64_t(n), text, args);
    std::lock_guard lock(f->stream->mutex);
    return put(*f->stream, out.data(), out.size()) ? int(n) : -1;
}
int fprintf_(X64Context& c, File* f, const char* text) { return print(c, f, text, VarArgs(c, 2)); }
int vfprintf_(X64Context& c, File* f, const char* text, const void* list) { return print(c, f, text, VarArgs(list)); }
int printf_(X64Context& c, const char* text) { return print(c, &standard()[1], text, VarArgs(c, 1)); }
int puts_(X64Context& c, const char* text) { return fputs_(c, text, &standard()[1]) < 0 || fputc_(c, '\n', &standard()[1]) < 0 ? -1 : 0; }

const Export kExports[] = {
    NUE_CRT_AS("__iob_func", standard, Done, "standard output and error go to NUE's log"),
    NUE_CRT_AS("fopen", fopen_, Done, "no \"ccs=\": files are bytes"), NUE_CRT_AS("fopen_s", fopen_s_, Done, ""), NUE_CRT_AS("_fsopen", fsopen_, Done, ""), NUE_CRT_AS("fclose", fclose_, Done, ""),
    NUE_CRT_AS("fflush", fflush_, Done, ""), NUE_CRT_AS("fwrite", fwrite_, Done, ""), NUE_CRT_AS("fread", fread_, Done, ""), NUE_CRT_AS("fgets", fgets_, Done, ""), NUE_CRT_AS("fgetc", fgetc_, Done, ""),
    NUE_CRT_AS("fputc", fputc_, Done, ""), NUE_CRT_AS("fputs", fputs_, Done, ""), NUE_CRT_AS("puts", puts_, Done, ""), NUE_CRT_AS("fseek", fseek_, Done, ""), NUE_CRT_AS("_fseeki64", fseeki64_, Done, ""),
    NUE_CRT_AS("ftell", ftell_, Done, ""), NUE_CRT_AS("_ftelli64", ftelli64_, Done, ""), NUE_CRT_AS("feof", feof_, Done, ""), NUE_CRT_AS("ferror", ferror_, Done, ""),
    NUE_CRT_AS("fprintf", fprintf_, Done, ""), NUE_CRT_AS("vfprintf", vfprintf_, Done, ""), NUE_CRT_AS("printf", printf_, Done, "to NUE's log"),
};
}  // namespace
void write_output(const void* data, uint64_t bytes) { Stream& s = *standard()[1].stream; std::lock_guard lock(s.mutex); put(s, data, size_t(bytes)); }
void add_stdio() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
