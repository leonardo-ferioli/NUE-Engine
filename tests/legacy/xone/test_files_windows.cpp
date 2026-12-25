// Files over NUE's virtual file system against the real Windows: the same script in two folders.
#include "both.hpp"
using namespace both;

constexpr uint32_t kRead = GENERIC_READ, kWrite = GENERIC_WRITE;
template <class S> uint64_t open(const char* name, uint32_t access, uint32_t share, uint32_t disposition, uint32_t flags = FILE_ATTRIBUTE_NORMAL) {
    return S::CreateFileW(S::path(name).c_str(), access, share, nullptr, disposition, flags, nullptr);
}
template <class S> void result_of_open(Log& log, const char* what, uint64_t h, bool always = false) {
    const uint32_t error = uint32_t(S::GetLastError());
    Line{log, "%s: %s %u", what, h == ~0ull ? "no" : "yes", h == ~0ull || always ? error : 0};
}

template <class S> void create_and_read(Log& log) {
    result_of_open<S>(log, "missing", open<S>("none.txt", kRead, 1, OPEN_EXISTING));
    result_of_open<S>(log, "missing folder", open<S>("none/none.txt", kRead, 1, OPEN_EXISTING));
    result_of_open<S>(log, "new in a missing folder", open<S>("none/none.txt", kWrite, 1, CREATE_NEW));
    result_of_open<S>(log, "bad name", open<S>("a?b", kRead, 1, OPEN_EXISTING));
    result_of_open<S>(log, "truncate without writing", open<S>("none.txt", kRead, 1, TRUNCATE_EXISTING));
    uint64_t h = open<S>("a.txt", kRead | kWrite, 0, CREATE_NEW);
    result_of_open<S>(log, "new", h, true);
    result_of_open<S>(log, "shared with nobody", open<S>("a.txt", kRead, 7, OPEN_EXISTING));
    uint32_t n = 99;
    Line{log, "write %u %u", failed<S>(S::WriteFile(h, "0123456789", 10, &n, nullptr)), n};
    int64_t position = 0, size = 0;
    Line{log, "seek %u %lld", failed<S>(S::SetFilePointerEx(h, -4, &position, FILE_END)), (long long)position};
    char text[32] = {};
    Line{log, "read %u %u %s", failed<S>(S::ReadFile(h, text, 20, &n, nullptr)), n, text};
    Line{log, "at the end %u %u", failed<S>(S::ReadFile(h, text, 20, &n, nullptr)), n};
    Line{log, "before the start %u", failed<S>(S::SetFilePointerEx(h, -1, nullptr, FILE_BEGIN))};
    S::SetFilePointerEx(h, 4, nullptr, FILE_BEGIN);
    Line{log, "cut %u", failed<S>(S::SetEndOfFile(h))};
    Line{log, "size %u %lld", failed<S>(S::GetFileSizeEx(h, &size)), (long long)size};
    S::SetFilePointerEx(h, 8, nullptr, FILE_BEGIN);
    S::WriteFile(h, "X", 1, &n, nullptr);
    S::GetFileSizeEx(h, &size);
    S::SetFilePointerEx(h, 0, nullptr, FILE_BEGIN);
    S::ReadFile(h, text, 32, &n, nullptr);
    Line{log, "hole: %lld, %u bytes, %d %d %c", (long long)size, n, text[3], text[5], text[8]};
    struct { int64_t allocated, end; uint32_t links; uint8_t deleting, directory; } standard;
    Line{log, "information %u: %lld links %u deleting %u directory %u", failed<S>(S::GetFileInformationByHandleEx(h, 1, &standard, 0x18)), (long long)standard.end, standard.links, standard.deleting, standard.directory};
    Line{log, "information too small %u", failed<S>(S::GetFileInformationByHandleEx(h, 1, &standard, 8))};
    Line{log, "flush %u", failed<S>(S::FlushFileBuffers(h))};
    Line{log, "pointer %u", (unsigned)S::SetFilePointer(h, 3, nullptr, FILE_BEGIN)};
    int32_t high = 1;
    Line{log, "pointer %u high %d", (unsigned)S::SetFilePointer(h, 3, &high, FILE_BEGIN), high};
    Line{log, "close %u %u", failed<S>(S::CloseHandle(h)), failed<S>(S::CloseHandle(h))};
    result_of_open<S>(log, "new again", open<S>("a.txt", kWrite, 0, CREATE_NEW));
    h = open<S>("A.TXT", kRead, 1, OPEN_EXISTING);
    result_of_open<S>(log, "another case", h);
    Line{log, "write to a reader %u", failed<S>(S::WriteFile(h, "1", 1, &n, nullptr))};
    const uint64_t second = open<S>("a.txt", kRead, 1, OPEN_EXISTING);
    result_of_open<S>(log, "two readers", second);
    result_of_open<S>(log, "a writer now", open<S>("a.txt", kWrite, 3, OPEN_EXISTING));
    Line{log, "delete what is open %u", failed<S>(S::DeleteFileW(S::path("a.txt").c_str()))};
    S::CloseHandle(second); S::CloseHandle(h);
    h = open<S>("a.txt", kWrite, 0, OPEN_ALWAYS); result_of_open<S>(log, "open always", h, true); S::CloseHandle(h);
    h = open<S>("a.txt", kWrite, 0, CREATE_ALWAYS); result_of_open<S>(log, "create always", h, true); S::GetFileSizeEx(h, &size); Line{log, "empty %lld", (long long)size}; S::CloseHandle(h);
    h = open<S>("log.txt", FILE_APPEND_DATA, 1, OPEN_ALWAYS); S::WriteFile(h, "one", 3, &n, nullptr); S::CloseHandle(h);
    h = open<S>("log.txt", FILE_APPEND_DATA, 1, OPEN_ALWAYS); S::WriteFile(h, "two", 3, &n, nullptr); S::CloseHandle(h);
    h = open<S>("log.txt", kRead, 1, OPEN_EXISTING); std::memset(text, 0, sizeof text); S::ReadFile(h, text, 30, &n, nullptr); Line{log, "appended %s", text}; S::CloseHandle(h);
    h = open<S>("gone.txt", kWrite, 0, CREATE_NEW, 0x04000000); S::CloseHandle(h);
    result_of_open<S>(log, "deleted on close", open<S>("gone.txt", kRead, 1, OPEN_EXISTING));
    struct { uint32_t size, attributes, flags, qos; void* security; void* like; } extended{0x20, 0x80, 0x08000000, 0, nullptr, nullptr};
    h = S::CreateFile2(S::path("a.txt").c_str(), kRead, 1, OPEN_EXISTING, &extended); result_of_open<S>(log, "CreateFile2", h); S::CloseHandle(h);
    Line{log, "delete %u %u", failed<S>(S::DeleteFileW(S::path("a.txt").c_str())), failed<S>(S::DeleteFileW(S::path("a.txt").c_str()))};
    S::DeleteFileW(S::path("log.txt").c_str());
}

template <class S> void directories(Log& log) {
    const auto p = [](const char* s) { return S::path(s); };
    Line{log, "make %u %u", failed<S>(S::CreateDirectoryW(p("dir").c_str(), nullptr)), failed<S>(S::CreateDirectoryW(p("dir").c_str(), nullptr))};
    Line{log, "without parent %u", failed<S>(S::CreateDirectoryW(p("no\\dir").c_str(), nullptr))};
    result_of_open<S>(log, "open as a file", open<S>("dir", kRead, 1, OPEN_EXISTING));
    uint64_t h = open<S>("dir", kRead, 7, OPEN_EXISTING, 0x02000000); result_of_open<S>(log, "open as a folder", h); S::CloseHandle(h);
    for (const char* name : {"dir\\b.dat", "dir\\A.txt", "dir\\c", "dir\\noext.x.y", "dir\\Zeta.TXT", "dir\\q.r.txt", "dir\\qq.r"}) { h = open<S>(name, kWrite, 0, CREATE_NEW); uint32_t n; S::WriteFile(h, name, uint32_t(std::strlen(name)), &n, nullptr); S::CloseHandle(h); }
    S::CreateDirectoryW(p("dir\\sub").c_str(), nullptr);
    for (const char* pattern : {"*", "*.*", "*.txt", "*.", "?.*", "no*.x*", "sub", "A.TXT", "*z*", "none", "????.txt", "*.?", "*x.*", "a*.*t", "*.x.y", "*.x.", "z???.*", "b?.dat", ".", "??", "?.?.txt", "q?r*", "q*.r", "*.r.*", "q?.?", "??????"}) {
        struct { uint32_t attributes; layer::FileTime times[3]; uint32_t high, low, reserved[2]; char16_t name[260], other[14 + 16]; } d;
        std::string names;
        uint64_t f = S::FindFirstFileExW(p(("dir\\" + std::string(pattern)).c_str()).c_str(), 1, &d, 0, nullptr, 0);
        if (f == ~0ull) { Line{log, "%s: %u", pattern, (unsigned)S::GetLastError()}; continue; }
        do names += layer::utf8(d.name) + ":" + std::to_string(d.attributes & 0x11) + ":" + std::to_string(d.low) + " "; while (uint32_t(S::FindNextFileW(f, &d)));
        Line{log, "%s: %s, end %u", pattern, names.c_str(), (unsigned)S::GetLastError()};
        S::FindClose(f);
    }
    char ansi[320 + 64];
    uint64_t f = S::FindFirstFileExA(layer::utf8(p("dir\\*.dat").c_str()).c_str(), 0, ansi, 0, nullptr, 0);
    Line{log, "ansi %d %s, next %u", f != ~0ull, ansi + 44, failed<S>(S::FindNextFileA(f, ansi))};
    S::FindClose(f);
    f = S::FindFirstFileExW(p("no\\*").c_str(), 0, ansi, 0, nullptr, 0);
    Line{log, "missing folder %d %u", f != ~0ull, (unsigned)S::GetLastError()};
    Line{log, "remove a full one %u, a file %u, nothing %u", failed<S>(S::RemoveDirectoryW(p("dir").c_str())), failed<S>(S::RemoveDirectoryW(p("dir\\c").c_str())), failed<S>(S::RemoveDirectoryW(p("dir\\q").c_str()))};
    Line{log, "delete a folder %u", failed<S>(S::DeleteFileW(p("dir\\sub").c_str()))};
    Line{log, "remove %u", failed<S>(S::RemoveDirectoryW(p("dir\\sub").c_str()))};

    struct { uint32_t attributes; layer::FileTime created, accessed, written; uint32_t high, low; } a;
    Line{log, "attributes %u: %x %u", failed<S>(S::GetFileAttributesExW(p("dir\\b.dat").c_str(), 0, &a)), a.attributes, a.low};
    layer::FileTime now;
    S::GetSystemTimeAsFileTime(&now);
    const auto v = [](const layer::FileTime& t) { return int64_t(uint64_t(t.high) << 32 | t.low); };
    Line{log, "written just now %d", v(now) - v(a.written) < 100000000 && v(now) - v(a.written) > -100000000};
    Line{log, "attributes of a folder %u: %x", failed<S>(S::GetFileAttributesExW(p("dir").c_str(), 0, &a)), a.attributes};
    Line{log, "of nothing %u %u", failed<S>(S::GetFileAttributesExW(p("zzz").c_str(), 0, &a)), failed<S>(S::GetFileAttributesExW(p("zz\\zz").c_str(), 0, &a))};

    Line{log, "move onto another %u", failed<S>(S::MoveFileExW(p("dir\\b.dat").c_str(), p("dir\\c").c_str(), 0))};
    Line{log, "replace %u", failed<S>(S::MoveFileExW(p("dir\\b.dat").c_str(), p("dir\\c").c_str(), 1))};
    Line{log, "from nothing %u", failed<S>(S::MoveFileExW(p("dir\\b.dat").c_str(), p("dir\\c").c_str(), 1))};
    Line{log, "to a missing folder %u", failed<S>(S::MoveFileExW(p("dir\\c").c_str(), p("no\\c").c_str(), 1))};
    Line{log, "only the case %u", failed<S>(S::MoveFileExW(p("dir\\c").c_str(), p("dir\\C").c_str(), 0))};
    struct { uint32_t size, flags; void* rest[3]; } copy{32, 1, {}};
    Line{log, "copy %x %x", (unsigned)S::copy(p("dir\\c").c_str(), p("dir\\d").c_str(), nullptr), (unsigned)S::copy(p("dir\\c").c_str(), p("dir\\d").c_str(), &copy)};
    Line{log, "copy of nothing %x", (unsigned)S::copy(p("dir\\q").c_str(), p("dir\\d").c_str(), nullptr)};
    S::GetFileAttributesExW(p("dir\\d").c_str(), 0, &a);
    Line{log, "copied %u bytes", a.low};
    uint64_t available = 0, total = 0, free = 0;
    Line{log, "space %u total %llu", failed<S>(S::GetDiskFreeSpaceExW(p("").c_str(), &available, &total, &free)), (unsigned long long)total};
}

template <class S> void overlapped(Log& log) {
    uint64_t h = open<S>("big.bin", kWrite, 0, CREATE_ALWAYS);
    std::vector<uint32_t> data(100000);
    for (uint32_t i = 0; i < data.size(); ++i) data[i] = i * 7;
    uint32_t n = 0;
    S::WriteFile(h, data.data(), uint32_t(data.size() * 4), &n, nullptr);
    S::CloseHandle(h);
    h = open<S>("big.bin", kRead, 1, OPEN_EXISTING, 0x40000000);
    const auto pending = [](uint64_t r) { return uint32_t(r) || S::GetLastError() == ERROR_IO_PENDING; };
    std::vector<uint32_t> in(1000);
    layer::Overlapped o{};
    o.event = S::CreateEventW(nullptr, 1, 0, nullptr);
    o.offset = 40000;
    Line{log, "without OVERLAPPED %u", failed<S>(S::ReadFile(h, in.data(), 4000, &n, nullptr))};
    Line{log, "read %d", pending(S::ReadFile(h, in.data(), 4000, nullptr, &o))};
    Line{log, "result %u %u, first %u, status %llu", failed<S>(S::GetOverlappedResult(h, &o, &n, 1)), n, in[0], (unsigned long long)o.internal};
    Line{log, "event %u", (unsigned)S::WaitForSingleObject(o.event, 0)};
    o.offset = 399000;
    if (pending(S::ReadFile(h, in.data(), 4000, nullptr, &o))) Line{log, "at the edge %u %u", failed<S>(S::GetOverlappedResultEx(h, &o, &n, 5000, 0)), n};
    o.offset = 500000;
    Line{log, "past the end %u", failed<S>(S::ReadFile(h, in.data(), 4000, nullptr, &o))};
    Line{log, "its result %u %u", failed<S>(S::GetOverlappedResult(h, &o, &n, 1)), n};
    S::CloseHandle(o.event);
    const uint64_t port = S::CreateIoCompletionPort(h, 0, 77, 0);
    Line{log, "second port %d %u", S::CreateIoCompletionPort(h, 0, 77, 0) != 0, (unsigned)S::GetLastError()};
    std::vector<layer::Overlapped> many(16);
    std::vector<uint32_t> parts(16 * 1000);
    for (uint32_t i = 0; i < 16; ++i) { many[i] = {}; many[i].offset = i * 4000; if (!pending(S::ReadFile(h, &parts[i * 1000], 4000, nullptr, &many[i]))) Line{log, "read %u failed", i}; }
    uint32_t good = 0;
    for (uint32_t i = 0; i < 16; ++i) {
        uint64_t key = 0; layer::Overlapped* done = nullptr;
        if (uint32_t(S::GetQueuedCompletionStatus(port, &n, &key, &done, 5000)) && key == 77 && n == 4000 && done >= many.data() && done < many.data() + 16) ++good;
    }
    bool same = true;
    for (uint32_t i = 0; i < 16000; ++i) same &= parts[i] == i * 7;
    Line{log, "through the port %u, data %d", good, same};
    S::CloseHandle(h); S::CloseHandle(port);
    h = open<S>("big.bin", kRead, 1, OPEN_EXISTING);        // an OVERLAPPED on a handle that is not overlapped: a position
    o = {};
    o.offset = 8;
    Line{log, "position %u %u %u", failed<S>(S::ReadFile(h, in.data(), 4, &n, &o)), n, in[0]};
    int64_t at = 0;
    S::SetFilePointerEx(h, 0, &at, FILE_CURRENT);
    o.offset = 500000;
    Line{log, "moved to %lld, past the end %u", (long long)at, failed<S>(S::ReadFile(h, in.data(), 4, &n, &o))};
    S::CloseHandle(h);
}

TEST_CASE(read_only_drive) {
    CHECK_EQ(layer::CreateFileW(u"G:\\new.txt", kWrite, 0, nullptr, CREATE_NEW, 0, 0), ~0ull);
    CHECK_EQ(layer::GetLastError(), 5u);
    CHECK_EQ(layer::CreateFileW(u"Q:\\new.txt", kRead, 0, nullptr, OPEN_EXISTING, 0, 0), ~0ull);
    CHECK_EQ(layer::GetLastError(), 3u);
    const uint64_t h = layer::CreateFileW(u"big.bin", kRead, 1, nullptr, OPEN_EXISTING, 0, 0);     // relative: the package's drive
    CHECK(h != ~0ull);
    layer::CloseHandle(h);
    CHECK(layer::CreateFileW(u"\\\\?\\G:\\..\\..\\big.bin", kRead, 1, nullptr, OPEN_EXISTING, 0, 0) != ~0ull);       // cannot leave the drive
}

TEST_MAIN_BEGIN
    Folders folders("files");
    COMPARE(create_and_read);
    COMPARE(directories);
    COMPARE(overlapped);
    RUN(read_only_drive);
TEST_MAIN_END
