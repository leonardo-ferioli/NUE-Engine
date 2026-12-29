// The console's file functions, called as a title does, in a temporary folder that the test makes and removes: /app0 may only be read, /data and /temp0 are
// folders of this machine, /download0 is a path of NUE's virtual file system, and /big has a file of more than 4 GiB that takes no room anywhere. What makes a
// title wait (asynchronous requests, sockets behind descriptors, poll, flock) is in test_aio.cpp.
#include "nue_test.h"
#include "support/guest.hpp"

#include "files/mounts.hpp"
#include "files/types.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::system::files;                        // the numbers and the structures
namespace fs = std::filesystem;

namespace {

const char* const kNoText = nullptr;
template <class R = int32_t, class... A> R k(const char* name, A... arguments) { return guest::import<R>("libkernel", name, arguments...); }
template <class R = int32_t, class... A> R p(const char* name, A... arguments) { return guest::import<R>("libScePosix", name, arguments...); }
template <class... A> bool fails(int32_t error, const char* name, A... arguments) {                                   // sceKernel...: a kernel error
    const int32_t got = k(name, arguments...);
    if (got != kernel_error(error)) std::printf("  %s answers %08x, not %08x\n", name, unsigned(got), unsigned(kernel_error(error)));
    return got == kernel_error(error);
}
template <class... A> bool posix_fails(int32_t error, const char* name, A... arguments) {                             // -1 and errno
    services().set_errno(0);
    const int32_t got = p(name, arguments...);
    if (got != -1 || services().get_errno() != error) std::printf("  %s answers %d with errno %d, not %d\n", name, got, services().get_errno(), error);
    return got == -1 && services().get_errno() == error;
}

fs::path g_folder;                                                       // app/, data/, temp/, more/, saves/ of this run
std::string utf8(const fs::path& path) { const std::u8string s = path.generic_u8string(); return {s.begin(), s.end()}; }
void host_file(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::string host_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int32_t opened(const char* path, int32_t flags = kReadOnly) {
    const int32_t d = k("sceKernelOpen", path, flags, 0777);
    if (d < 0) std::printf("  sceKernelOpen %s with %x answers %08x\n", path, unsigned(flags), unsigned(d));
    CHECK(d >= 3);
    return d;
}
void closed(int32_t d) { CHECK_EQ(k("sceKernelClose", d), 0); }
void put(const char* path, const std::string& text) {
    const int32_t d = opened(path, kWriteOnly | kCreate | kTruncate);
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, text.data(), text.size()), int64_t(text.size()));
    closed(d);
}
std::string text_of(const char* path) {
    const int32_t d = opened(path);
    std::string text(4096, '?');
    const int64_t n = k<int64_t>("sceKernelRead", d, text.data(), text.size());
    text.resize(n < 0 ? 0 : size_t(n));
    closed(d);
    return text;
}
Stat status(const char* path) {
    Stat s{};
    const int32_t error = k("sceKernelStat", path, &s);
    if (error) std::printf("  sceKernelStat %s answers %08x\n", path, unsigned(error));
    CHECK_EQ(error, 0);
    return s;
}
bool there(const char* path) { return k("sceKernelCheckReachability", path) == 0; }

struct Listed { std::string name; uint32_t inode; uint8_t type; uint32_t at, bytes; };
// Everything a directory has from its position on, `step` bytes at a time.
std::vector<Listed> listed(int32_t d, size_t step) {
    std::vector<Listed> all;
    uint32_t at = 0;
    for (;;) {
        std::vector<uint8_t> buffer(step, 0xEE);
        const int64_t n = k<int64_t>("sceKernelGetdents", d, buffer.data(), buffer.size());
        CHECK(n >= 0 && n <= int64_t(step));
        if (n <= 0) return all;
        for (size_t i = 0; i < size_t(n);) {
            DirectoryRecord r;
            std::memcpy(&r, buffer.data() + i, sizeof r);
            const char* const name = reinterpret_cast<const char*>(buffer.data() + i + sizeof r);
            CHECK(r.bytes >= sizeof r + r.name_length + 1 && i + r.bytes <= size_t(n) && r.inode != 0 && std::strlen(name) == r.name_length);
            if (r.bytes < sizeof r) return all;
            all.push_back({name, r.inode, r.type, at, r.bytes});
            i += r.bytes;
            at += r.bytes;
        }
    }
}
std::set<std::string> names_in(const char* path, size_t step = 4096) {
    const int32_t d = opened(path, kReadOnly | kDirectoryOnly);
    std::set<std::string> names;
    for (const Listed& l : listed(d, step)) CHECK(names.insert(l.name).second);
    closed(d);
    CHECK(names.erase(".") == 1 && names.erase("..") == 1);
    return names;
}

}  // namespace

TEST_CASE(opening) {
    CHECK(fails(kEFAULT, "sceKernelOpen", kNoText, 0, 0) && fails(kENOENT, "sceKernelOpen", "", 0, 0));
    CHECK(fails(kENOENT, "sceKernelOpen", "/app0/none.bin", 0, 0) && fails(kENOENT, "sceKernelOpen", "/app0/none/none.bin", 0, 0) &&
          fails(kENOENT, "sceKernelOpen", "/nowhere/a", 0, 0));
    CHECK(fails(kENOTDIR, "sceKernelOpen", "/app0/readme.txt/a", 0, 0) && fails(kENOTDIR, "sceKernelOpen", "/app0/readme.txt/", 0, 0) &&
          fails(kENOTDIR, "sceKernelOpen", "/app0/readme.txt", kDirectoryOnly, 0));
    CHECK(fails(kEINVAL, "sceKernelOpen", "/data/a", 3, 0) && fails(kEINVAL, "sceKernelOpen", "/data/a", kTruncate, 0));
    CHECK(fails(kENAMETOOLONG, "sceKernelOpen", ("/data/" + std::string(256, 'n')).c_str(), kCreate | kReadWrite, 0));
    std::string deep = "/data";
    while (deep.size() < 1024) deep += "/folder";
    CHECK(fails(kENAMETOOLONG, "sceKernelOpen", deep.c_str(), 0, 0));

    CHECK(fails(kENOENT, "sceKernelOpen", "/data/new.txt", kReadWrite, 0) && fails(kENOENT, "sceKernelOpen", "/data/none/new.txt", kReadWrite | kCreate, 0));
    CHECK(!fs::exists(g_folder / "data" / "none"));                      // a missing folder is not made along with the file
    int32_t d = opened("/data/new.txt", kReadWrite | kCreate | kExclusive);
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, "hello", uint64_t(5)), 5);
    closed(d);
    CHECK(host_text(g_folder / "data" / "new.txt") == "hello");
    CHECK(fails(kEEXIST, "sceKernelOpen", "/data/new.txt", kReadWrite | kCreate | kExclusive, 0) &&
          fails(kEEXIST, "sceKernelOpen", "/data", kCreate | kExclusive, 0));
    d = opened("/data/new.txt", kWriteOnly | kCreate);                   // there already: nothing happens to it
    closed(d);
    CHECK(text_of("/data/new.txt") == "hello");
    d = opened("/data/new.txt", kReadWrite | kTruncate);
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromEnd), 0);
    closed(d);
    d = opened("/data/empty.txt", kReadOnly | kCreate);                  // made, and then only read
    char c = 0;
    CHECK(k<int64_t>("sceKernelRead", d, &c, uint64_t(1)) == 0 && k("sceKernelWrite", d, "x", uint64_t(1)) == kernel_error(kEBADF));
    closed(d);
    CHECK(fs::exists(g_folder / "data" / "empty.txt"));

    CHECK(fails(kEISDIR, "sceKernelOpen", "/data", kReadWrite, 0) && fails(kEISDIR, "sceKernelOpen", "/app0/levels", kWriteOnly, 0) &&
          fails(kEISDIR, "sceKernelOpen", "/data", kReadWrite | kCreate, 0));
    closed(opened("/app0/levels"));                                      // a directory opens for reading without being asked for as one
    CHECK(fails(kEBADF, "sceKernelClose", 700) && fails(kEBADF, "sceKernelClose", -1) && fails(kEBADF, "sceKernelClose", 1024));

    d = p("open", "/app0/levels", 0, 0);
    const int32_t inside = p("openat", d, "one.bin", 0, 0), here = p("openat", kWorkingDirectory, "readme.txt", 0, 0);
    const int32_t absolute = p("openat", 999, "/app0/readme.txt", 0, 0);
    CHECK(d >= 3 && inside >= 3 && here >= 3 && absolute >= 3);
    CHECK(posix_fails(kENOTDIR, "openat", inside, "one.bin", 0, 0) && posix_fails(kEBADF, "openat", 999, "one.bin", 0, 0) &&
          posix_fails(kENOENT, "open", "/app0/none", 0, 0));
    for (const int32_t n : {d, inside, here, absolute}) CHECK_EQ(p("close", n), 0);
    CHECK(posix_fails(kEBADF, "close", d));
    d = p("creat", "/data/new.txt", 0666);
    CHECK(d >= 3 && p("close", d) == 0 && status("/data/new.txt").size == 0);
    CHECK(k("sceKernelUnlink", "/data/new.txt") == 0 && k("sceKernelUnlink", "/data/empty.txt") == 0);
}

TEST_CASE(reading_and_writing) {
    const int32_t d = opened("/data/work.bin", kReadWrite | kCreate);
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, "0123456789", uint64_t(10)), 10);
    char text[32] = {};
    CHECK_EQ(k<int64_t>("sceKernelRead", d, text, uint64_t(4)), 0);      // at the end
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(3), kFromStart), 3);
    CHECK(k<int64_t>("sceKernelRead", d, text, uint64_t(4)) == 4 && std::string(text, 4) == "3456");
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(-2), kFromHere), 5);
    CHECK(k<int64_t>("sceKernelRead", d, text, uint64_t(32)) == 5 && std::string(text, 5) == "56789");             // what there is
    CHECK(k<int64_t>("sceKernelPread", d, text, uint64_t(3), int64_t(1)) == 3 && std::string(text, 3) == "123");
    CHECK_EQ(k<int64_t>("sceKernelPwrite", d, "ab", uint64_t(2), int64_t(2)), 2);
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere), 10);                                           // neither of them moved it
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(-1), kFromEnd), 9);
    CHECK(fails(kEINVAL, "sceKernelLseek", d, int64_t(-1), kFromStart) && fails(kEINVAL, "sceKernelLseek", d, int64_t(0), 5) &&
          fails(kENOTTY, "sceKernelLseek", d, int64_t(0), kNextData));
    CHECK(fails(kEOVERFLOW, "sceKernelLseek", d, INT64_MAX, kFromEnd) && k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere) == 9);

    char a[3], b[8] = {}, c[8] = {};
    const Iovec into[] = {{a, 3}, {nullptr, 0}, {b, 2}, {c, 8}}, from[] = {{text, 1}, {const_cast<char*>("XYZ"), 3}};
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromStart), 0);
    CHECK(k<int64_t>("sceKernelReadv", d, into, 4) == 10 && std::string(a, 3) == "01a" && std::string(b, 2) == "b4" && std::string(c, 5) == "56789");
    text[0] = 'W';
    CHECK_EQ(k<int64_t>("sceKernelWritev", d, from, 2), 4);
    CHECK(k<int64_t>("sceKernelPreadv", d, into, 3, int64_t(9)) == 5 && std::string(a, 3) == "9WX" && std::string(b, 2) == "YZ");
    CHECK(k<int64_t>("sceKernelPwritev", d, from, 2, int64_t(0)) == 4 && k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere) == 14);
    CHECK(text_of("/data/work.bin") == "WXYZ456789WXYZ");
    CHECK(fails(kEINVAL, "sceKernelReadv", d, into, 0) && fails(kEINVAL, "sceKernelReadv", d, into, 1025) &&
          fails(kEFAULT, "sceKernelReadv", d, static_cast<const Iovec*>(nullptr), 1));
    CHECK(fails(kEFAULT, "sceKernelRead", d, static_cast<void*>(nullptr), uint64_t(1)) && fails(kEINVAL, "sceKernelPread", d, text, uint64_t(1), int64_t(-1)));
    CHECK(fails(kEBADF, "sceKernelRead", 700, text, uint64_t(1)) && k<int64_t>("sceKernelRead", d, static_cast<void*>(nullptr), uint64_t(0)) == 0);
    CHECK_EQ(k<int64_t>("sceKernelRead", 700, text, uint64_t(1)), int64_t(kernel_error(kEBADF)));                   // 64 bits, all of them negative

    // Behind the end: what was never written reads as zeros.
    CHECK_EQ(k<int64_t>("sceKernelPwrite", d, "!", uint64_t(1), int64_t(20)), 1);
    CHECK(k<int64_t>("sceKernelPread", d, text, uint64_t(32), int64_t(13)) == 8 && !std::memcmp(text, "Z\0\0\0\0\0\0!", 8));
    CHECK_EQ(k("sceKernelFtruncate", d, int64_t(4)), 0);
    CHECK(text_of("/data/work.bin") == "WXYZ" && fails(kEINVAL, "sceKernelFtruncate", d, int64_t(-1)) && fails(kEBADF, "sceKernelFtruncate", 700, int64_t(0)));
    CHECK(k("sceKernelFtruncate", d, int64_t(6)) == 0 && text_of("/data/work.bin") == std::string("WXYZ\0\0", 6));
    CHECK(k("sceKernelFsync", d) == 0 && k("sceKernelFdatasync", d) == 0 && k("sceKernelSync") == 0 && fails(kEBADF, "sceKernelFsync", 700));
    closed(d);

    const int32_t end = opened("/data/work.bin", kWriteOnly | kAppend), reader = opened("/data/work.bin");
    CHECK(k("sceKernelTruncate", "/data/work.bin", int64_t(2)) == 0);
    // Both at the end.
    CHECK(k<int64_t>("sceKernelWrite", end, "12", uint64_t(2)) == 2 && k<int64_t>("sceKernelPwrite", end, "34", uint64_t(2), int64_t(0)) == 2);
    CHECK_EQ(k<int64_t>("sceKernelLseek", end, int64_t(0), kFromHere), 4);
    CHECK(text_of("/data/work.bin") == "WX1234" && fails(kEBADF, "sceKernelRead", end, text, uint64_t(1)) &&
          fails(kEBADF, "sceKernelWrite", reader, "x", uint64_t(1)));
    CHECK(fails(kEINVAL, "sceKernelFtruncate", reader, int64_t(0)) && k("sceKernelFsync", reader) == 0);
    closed(end), closed(reader);

    const int32_t q = p("open", "/data/work.bin", kReadWrite, 0);        // the POSIX names: the same, with errno
    CHECK(p<int64_t>("read", q, text, uint64_t(2)) == 2 && p<int64_t>("write", q, "--", uint64_t(2)) == 2 &&
          p<int64_t>("lseek", q, int64_t(0), kFromStart) == 0);
    CHECK(p<int64_t>("pread", q, text, uint64_t(6), int64_t(0)) == 6 && std::string(text, 6) == "WX--34" &&
          p<int64_t>("pwrite", q, "+", uint64_t(1), int64_t(5)) == 1);
    CHECK(p<int64_t>("readv", q, into, 1) == 3 && p<int64_t>("writev", q, from, 1) == 1 && p<int64_t>("preadv", q, into, 1, int64_t(3)) == 3 &&
          std::string(a, 3) == "W3+");
    CHECK(p<int64_t>("pwritev", q, from, 1, int64_t(0)) == 1 && p("ftruncate", q, int64_t(1)) == 0 && p("fsync", q) == 0 && k("fdatasync", q) == 0);
    CHECK(posix_fails(kEINVAL, "lseek", q, int64_t(-1), kFromStart) && posix_fails(kEBADF, "read", 700, text, uint64_t(1)) &&
          posix_fails(kEINVAL, "pwrite", q, "x", uint64_t(1), int64_t(-5)));
    CHECK_EQ(p<int64_t>("lseek", 700, int64_t(0), 0), -1);
    CHECK(p("close", q) == 0 && k("sceKernelUnlink", "/data/work.bin") == 0);
}

TEST_CASE(offsets_of_64_bits) {
    constexpr int64_t kSize = (int64_t(6) << 30) + 5;
    const int32_t d = opened("/big/ocean.bin");
    CHECK(status("/big/ocean.bin").size == kSize && k<int64_t>("sceKernelLseek", d, int64_t(-5), kFromEnd) == kSize - 5);
    uint64_t words[2] = {};
    CHECK(k<int64_t>("sceKernelRead", d, words, uint64_t(16)) == 5);
    for (const int64_t at : {int64_t(0), int64_t(0xFFFFFFF8), int64_t(1) << 32, (int64_t(5) << 30) + 8}) {           // every eight bytes are their own place
        CHECK(k<int64_t>("sceKernelPread", d, words, uint64_t(16), at) == 16 && words[0] == uint64_t(at) && words[1] == uint64_t(at) + 8);
        CHECK(k<int64_t>("sceKernelLseek", d, at, kFromStart) == at && k<int64_t>("sceKernelRead", d, words, uint64_t(8)) == 8 && words[0] == uint64_t(at));
        const Iovec one{words, 8};
        CHECK(k<int64_t>("sceKernelPreadv", d, &one, 1, at + 16) == 8 && words[0] == uint64_t(at) + 16);
    }
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere), (int64_t(5) << 30) + 16);
    closed(d);
#if !defined(_WIN32)                                                     // Windows would write all the zeros
    const int32_t w = opened("/data/far.bin", kReadWrite | kCreate);
    CHECK_EQ(k<int64_t>("sceKernelPwrite", w, "far", uint64_t(3), int64_t(5) << 30), 3);
    char text[4] = {};
    CHECK(k<int64_t>("sceKernelLseek", w, int64_t(0), kFromEnd) == (int64_t(5) << 30) + 3 &&
          k<int64_t>("sceKernelPread", w, text, uint64_t(3), int64_t(5) << 30) == 3 && std::string(text) == "far");
    CHECK(k<int64_t>("sceKernelPread", w, text, uint64_t(3), int64_t(1) << 30) == 3 && text[0] == 0 && k("sceKernelFtruncate", w, (int64_t(4) << 30) + 1) == 0);
    CHECK_EQ(status("/data/far.bin").size, (int64_t(4) << 30) + 1);
    closed(w);
    CHECK_EQ(k("sceKernelUnlink", "/data/far.bin"), 0);
#endif
}

TEST_CASE(names_in_another_case) {
    CHECK(text_of("/app0/LEVELS/One.BIN") == "level one" && text_of("/App0/levels/ONE.bin") == "level one");
    CHECK(status("/app0/Levels").inode == status("/app0/levels").inode && status("/app0/levels").inode != status("/app0/levels/one.bin").inode);
    CHECK_EQ(k("sceKernelMkdir", "/data/Saves", 0777), 0);
    CHECK(fails(kEEXIST, "sceKernelMkdir", "/data/saves", 0777));
    put("/data/SAVES/Slot.dat", "one");
    put("/data/saves/SLOT.DAT", "two");                                  // the same file
    CHECK(names_in("/data/saves") == std::set<std::string>{"Slot.dat"} && text_of("/data/saves/slot.dat") == "two");
    CHECK_EQ(k("sceKernelRename", "/data/saves/slot.dat", "/data/saves/SLOT.dat"), 0);                              // only its capitals
    CHECK(names_in("/data/saves") == std::set<std::string>{"SLOT.dat"} && text_of("/data/saves/slot.dat") == "two");
    CHECK(k("sceKernelUnlink", "/data/saves/slot.DAT") == 0 && k("sceKernelRmdir", "/data/SAVES") == 0 && !fs::exists(g_folder / "data" / "Saves"));
}

TEST_CASE(paths) {
    CHECK(text_of("readme.txt") == "read me" && text_of("levels/./one.bin") == "level one");                        // from /app0
    CHECK(text_of("/app0//levels///../readme.txt") == "read me" && text_of("/app0/levels/../../app0/readme.txt") == "read me");
    put("/data/a.txt", "a");
    CHECK(text_of("/app0/../data/a.txt") == "a" && text_of("../data/a.txt") == "a" && text_of("/../../data/./a.txt") == "a");
    // Next to the folders of the roots there is a file that no path may reach.
    CHECK(host_text(g_folder / "secret.txt") == "secret");
    for (const char* path : {"/app0/../secret.txt", "/data/../../secret.txt", "../secret.txt", "/app0/..\\secret.txt", "/app0/levels\\..\\..\\secret.txt",
                             "/data/..\\secret.txt", "/secret.txt"}) {
        CHECK(fails(kENOENT, "sceKernelOpen", path, 0, 0) && !there(path) && posix_fails(kENOENT, "access", path, 0));
    }
    CHECK(fails(kEINVAL, "sceKernelOpen", "/data/..\\out.txt", kCreate | kWriteOnly, 0) && !fs::exists(g_folder / "out.txt"));
    CHECK(there("/app0/readme.txt") && there("/app0") && there("/") && !there("readme.txt") && !there("") &&
          fails(kENOENT, "sceKernelCheckReachability", kNoText));
    CHECK(fails(kENOENT, "sceKernelCheckReachability", ("/app0/" + std::string(300, 'x')).c_str()));

    std::string host;
    CHECK(services().resolve_path("/app0/levels/../readme.txt", false, host) && nue_vfs_exists(host.c_str()));
    CHECK(!services().resolve_path("/app0/new.txt", true, host) && !services().resolve_path("/nowhere/a", false, host) &&
          !services().resolve_path(nullptr, false, host));
    CHECK(services().resolve_path("/download0/new.txt", true, host) && host == "ps4test:download/new.txt" && !nue_vfs_exists(host.c_str()));
    CHECK(posix_fails(kEPERM, "chdir", "/data") && posix_fails(kEFAULT, "chdir", kNoText));
    CHECK_EQ(k("sceKernelUnlink", "/data/a.txt"), 0);
}

TEST_CASE(roots_that_are_only_read) {
    for (const int32_t flags : std::initializer_list<int32_t>{kWriteOnly, kReadWrite, kReadWrite | kTruncate, kReadWrite | kCreate}) {
        CHECK(fails(kEROFS, "sceKernelOpen", "/app0/readme.txt", flags, 0));
    }
    CHECK(fails(kEROFS, "sceKernelOpen", "/app0/new.txt", kReadWrite | kCreate, 0) && fails(kEROFS, "sceKernelOpen", "/new.txt", kReadWrite | kCreate, 0));
    closed(opened("/app0/readme.txt", kReadOnly | kCreate));             // it is there, and nothing is written
    CHECK(fails(kEROFS, "sceKernelMkdir", "/app0/new", 0777) && fails(kEEXIST, "sceKernelMkdir", "/app0/levels", 0777) &&
          fails(kEROFS, "sceKernelMkdir", "/new", 0777));
    CHECK(fails(kEROFS, "sceKernelRmdir", "/app0/levels") && fails(kEROFS, "sceKernelUnlink", "/app0/readme.txt") &&
          fails(kEROFS, "sceKernelRename", "/app0/readme.txt", "/app0/b.txt"));
    CHECK(fails(kEROFS, "sceKernelTruncate", "/app0/readme.txt", int64_t(0)) && fails(kEROFS, "sceKernelChmod", "/app0/readme.txt", 0777));
    CHECK(fails(kEROFS, "sceKernelUtimes", "/app0/readme.txt", static_cast<const Timeval*>(nullptr)) &&
          posix_fails(kEROFS, "access", "/app0/readme.txt", kMayWrite));
    CHECK(p("access", "/app0/readme.txt", kMayRead | kMayExecute) == 0 && host_text(g_folder / "app" / "readme.txt") == "read me");
}

TEST_CASE(making_and_removing) {
    CHECK(k("sceKernelMkdir", "/data/a", 0777) == 0 && k("sceKernelMkdir", "/data/a/b/", 0777) == 0 && fs::is_directory(g_folder / "data" / "a" / "b"));
    CHECK(fails(kEEXIST, "sceKernelMkdir", "/data/a", 0777) && fails(kENOENT, "sceKernelMkdir", "/data/x/y", 0777) &&
          fails(kEFAULT, "sceKernelMkdir", kNoText, 0777));
    put("/data/a/f.txt", "f");
    CHECK(fails(kEEXIST, "sceKernelMkdir", "/data/a/f.txt", 0777) && fails(kENOTDIR, "sceKernelMkdir", "/data/a/f.txt/g", 0777));
    CHECK(fails(kENOTEMPTY, "sceKernelRmdir", "/data/a") && fails(kENOTDIR, "sceKernelRmdir", "/data/a/f.txt") &&
          fails(kENOENT, "sceKernelRmdir", "/data/none") && fails(kEBUSY, "sceKernelRmdir", "/data"));
    CHECK(fails(kEPERM, "sceKernelUnlink", "/data/a/b") && fails(kENOENT, "sceKernelUnlink", "/data/a/none"));

    CHECK(k("sceKernelRename", "/data/a/f.txt", "/data/a/b/g.txt") == 0 && !there("/data/a/f.txt") && text_of("/data/a/b/g.txt") == "f");
    put("/data/a/h.txt", "h");
    // Over another one.
    CHECK(k("sceKernelRename", "/data/a/h.txt", "/data/a/b/g.txt") == 0 && text_of("/data/a/b/g.txt") == "h" && !there("/data/a/h.txt"));
    CHECK(fails(kEISDIR, "sceKernelRename", "/data/a/b/g.txt", "/data/a/b"));
    CHECK(fails(kEINVAL, "sceKernelRename", "/data/a", "/data/a/b/c") && fails(kENOENT, "sceKernelRename", "/data/none", "/data/b") &&
          fails(kENOENT, "sceKernelRename", "/data/a", "/data/none/b"));
    CHECK(fails(kEXDEV, "sceKernelRename", "/data/a/b/g.txt", "/temp0/g.txt") && fails(kEROFS, "sceKernelRename", "/data/a/b/g.txt", "/app0/g.txt") &&
          fails(kEBUSY, "sceKernelRename", "/data", "/data/x"));
    CHECK(k("sceKernelRename", "/data/a", "/data/a") == 0);
    CHECK(k("sceKernelMkdir", "/data/c", 0777) == 0 && k("sceKernelMkdir", "/data/full", 0777) == 0);
    put("/data/full/x", "x");
    CHECK(fails(kENOTEMPTY, "sceKernelRename", "/data/a", "/data/full") && fails(kENOTDIR, "sceKernelRename", "/data/a", "/data/full/x") &&
          fails(kEISDIR, "sceKernelRename", "/data/full/x", "/data/c"));
    // Over an empty folder.
    CHECK(k("sceKernelRename", "/data/a", "/data/c") == 0 && text_of("/data/c/b/g.txt") == "h" && !there("/data/a"));

    CHECK(p("unlink", "/data/c/b/g.txt") == 0 && p("rmdir", "/data/c/b") == 0 && p("rename", "/data/c", "/data/d") == 0 && p("rmdir", "/data/d") == 0 &&
          p("unlink", "/data/full/x") == 0);
    CHECK(p("rmdir", "/data/full") == 0 && p("mkdir", "/data/e", 0777) == 0 && posix_fails(kEEXIST, "mkdir", "/data/e", 0777) &&
          posix_fails(kENOENT, "rename", "/data/z", "/data/y"));
    CHECK(posix_fails(kENOENT, "unlink", "/data/z") && p("rmdir", "/data/e") == 0 && posix_fails(kENOENT, "rmdir", "/data/e") &&
          fs::is_empty(g_folder / "data"));

    // The folder of a root is made when something goes into it.
    CHECK(!nue_vfs_exists("ps4test:download") && status("/download0").mode == (kDirectoryKind | 0777) && names_in("/download0").empty());
    put("/download0/patch.bin", "patch");
    CHECK(nue_vfs_exists("ps4test:download/patch.bin") && text_of("/DOWNLOAD0/patch.bin") == "patch" && k("sceKernelUnlink", "/download0/patch.bin") == 0);
}

TEST_CASE(directories) {
    CHECK_EQ(k("sceKernelMkdir", "/data/many", 0777), 0);
    CHECK_EQ(k("sceKernelMkdir", "/data/many/folder", 0777), 0);
    std::set<std::string> names{"folder"};
    for (int i = 0; i < 90; ++i) {
        const std::string name = "file" + std::to_string(i) + std::string(size_t(i * 7 % 60), 'x');
        put(("/data/many/" + name).c_str(), "");
        names.insert(name);
    }
    for (const size_t step : {size_t(512), size_t(1000), size_t(4096), size_t(65536)}) CHECK(names_in("/data/many", step) == names);

    int32_t d = opened("/data/many");                                    // as on the disk: blocks of 512 bytes, full to the end
    std::vector<Listed> all = listed(d, 1024);
    CHECK(all.size() == names.size() + 2 && all[0].name == "." && all[1].name == ".." && all[0].type == kRecordDirectory && all[1].type == kRecordDirectory);
    CHECK(all[0].inode == status("/data/many").inode && all[1].inode == status("/data").inode);
    for (const Listed& l : all) {
        CHECK(l.bytes % 4 == 0 && l.at / 512 == (l.at + l.bytes - 1) / 512);
        if (l.name[0] == '.') continue;
        CHECK(l.type == (l.name == "folder" ? kRecordDirectory : kRecordFile) && l.inode == status(("/data/many/" + l.name).c_str()).inode);
    }
    const int64_t size = all.back().at + all.back().bytes;
    Stat s{};
    CHECK(size % 512 == 0 && k("sceKernelFstat", d, &s) == 0 && s.size == size && s.mode == (kDirectoryKind | 0777));
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere), size);
    std::vector<uint8_t> a(size_t(size) + 2048), b(a.size());
    CHECK(k<int64_t>("sceKernelGetdents", d, a.data(), uint64_t(a.size())) == 0 && k<int64_t>("sceKernelRead", d, a.data(), uint64_t(a.size())) == 0);
    put("/data/many/late", "");                                          // a reading that starts again sees it
    CHECK(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromStart) == 0 && listed(d, 4096).size() == names.size() + 3);
    CHECK_EQ(k("sceKernelUnlink", "/data/many/late"), 0);
    const int64_t whole = k<int64_t>("sceKernelLseek", d, int64_t(0), kFromEnd);
    int64_t base = -1;
    CHECK(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromStart) == 0 && k<int64_t>("sceKernelGetdirentries", d, a.data(), uint64_t(512), &base) == 512 &&
          base == 0);
    CHECK(p<int64_t>("getdirentries", d, a.data() + 512, uint64_t(a.size()) - 512, &base) == whole - 512 && base == 512);
    CHECK(k<int64_t>("sceKernelPread", d, b.data(), uint64_t(b.size()), int64_t(0)) == whole && a == b);              // read() gives the same bytes
    CHECK(fails(kEINVAL, "sceKernelGetdents", d, a.data(), uint64_t(511)) && fails(kEBADF, "sceKernelGetdents", 700, a.data(), uint64_t(512)));
    CHECK(fails(kEBADF, "sceKernelWrite", d, "x", uint64_t(1)));
    closed(d);
    d = opened("/app0/readme.txt");
    CHECK(fails(kENOTDIR, "sceKernelGetdents", d, a.data(), uint64_t(512)) && posix_fails(kENOTDIR, "getdents", d, a.data(), uint64_t(512)));
    closed(d);

    d = opened("/app0");                                                 // as in a package
    all = listed(d, 512);
    CHECK(all.size() == 5);                                              // ".", "..", readme.txt, levels, numbers.bin
    for (const Listed& l : all) CHECK_EQ(l.bytes % 8, 0u);
    CHECK(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere) == 65536 && k("sceKernelFstat", d, &s) == 0 && s.size == 65536);
    closed(d);

    // Whoever removes the files of a directory while walking through it leaves none.
    d = opened("/data/many");
    std::vector<uint8_t> some(512);
    size_t removed = 0;
    for (int64_t n; (n = k<int64_t>("sceKernelGetdents", d, some.data(), uint64_t(some.size()))) > 0;) {
        for (size_t at = 0; at < size_t(n);) {
            DirectoryRecord r;
            std::memcpy(&r, some.data() + at, sizeof r);
            const std::string name = reinterpret_cast<const char*>(some.data() + at + sizeof r);
            if (r.type == kRecordFile) removed += k("sceKernelUnlink", ("/data/many/" + name).c_str()) == 0;
            at += r.bytes;
        }
    }
    closed(d);
    CHECK(removed == 90 && names_in("/data/many") == std::set<std::string>{"folder"});
    CHECK(k("sceKernelRmdir", "/data/many/folder") == 0 && k("sceKernelRmdir", "/data/many") == 0);

    CHECK((names_in("/") == std::set<std::string>{"app0", "big", "data", "dev", "download0", "temp0"}));
    const std::set<std::string> devices = names_in("/dev");
    CHECK(devices.count("null") && devices.count("urandom") && devices.count("stdin") && !devices.count("fd/0"));
}

TEST_CASE(what_is_told_of_a_file) {
    put("/data/s.bin", std::string(1000, 's'));
    Stat s = status("/data/s.bin");
    const int64_t now = nue_time_unix_ms() / 1000;
    CHECK(s.size == 1000 && s.blocks == 2 && s.block_size == 32768 && s.mode == (kRegularKind | 0666) && s.links == 1 && s.user == 0);
    CHECK(s.modified.seconds > now - 120 && s.modified.seconds < now + 120 && s.modified.nanoseconds >= 0 && s.modified.nanoseconds < 1'000'000'000);
    CHECK(s.device == status("/data").device && s.device != status("/app0").device);
    int32_t d = opened("/data/s.bin", kReadWrite);
    Stat same{};
    // A file that nobody touches has the same time whenever one looks.
    int differently = 0;
    for (int i = 0; i < 200; ++i) { const Stat again = status("/data/s.bin"); differently += std::memcmp(&s, &again, sizeof s) != 0; }
    CHECK_EQ(differently, 0);
    CHECK(k("sceKernelFstat", d, &same) == 0 && !std::memcmp(&s, &same, sizeof s) && p("fstat", d, &same) == 0 && p("stat", "/data/s.bin", &same) == 0);
    CHECK(k<int64_t>("sceKernelPwrite", d, "x", uint64_t(1), int64_t(4999)) == 1 && k("sceKernelFstat", d, &same) == 0 && same.size == 5000);
    closed(d);                                                           // Windows notes the time of what was written at the latest now
    d = opened("/data/s.bin", kReadWrite);
    s = status("/app0/readme.txt");
    CHECK(s.mode == (kRegularKind | 0555) && s.block_size == 65536 && s.size == 7);
    s = status("/app0");
    CHECK(s.mode == (kDirectoryKind | 0777) && s.size == 65536 && (status("/dev/null").mode & kKindMask) == kCharacterKind && status("/").inode == 2);
    CHECK(fails(kENOENT, "sceKernelStat", "/data/none", &s) && fails(kENOTDIR, "sceKernelStat", "/data/s.bin/x", &s) &&
          fails(kEFAULT, "sceKernelStat", "/data/s.bin", kNoText));
    CHECK(fails(kEBADF, "sceKernelFstat", 700, &s) && posix_fails(kENOENT, "stat", "/data/none", &s) && posix_fails(kEBADF, "fstat", 700, &s));

    Timeval times[2] = {{0, 0}, {1'400'000'000, 500'000}};
    const auto changed_then = [&](const char* path) {
        const Timespec t = status(path).modified;
        return t.seconds == 1'400'000'000 && t.nanoseconds == 500'000'000;
    };
    CHECK(k("sceKernelUtimes", "/data/s.bin", times) == 0 && changed_then("/data/s.bin"));
    CHECK(k("sceKernelUtimes", "/data/s.bin", static_cast<const Timeval*>(nullptr)) == 0 && status("/data/s.bin").modified.seconds > now - 120);
    CHECK(k("sceKernelFutimes", d, times) == 0 && changed_then("/data/s.bin") && p("utimes", "/data/s.bin", times) == 0 && p("futimes", d, times) == 0);
    times[1] = {-86'400, 0};                                             // a day before 1970
    CHECK(k("sceKernelUtimes", "/data/s.bin", times) == 0 && status("/data/s.bin").modified.seconds == -86'400);
    times[1].microseconds = 1'000'000;
    CHECK(fails(kEINVAL, "sceKernelUtimes", "/data/s.bin", times) && posix_fails(kENOENT, "utimes", "/data/none", times) &&
          posix_fails(kEBADF, "futimes", 700, times));

    CHECK(k("sceKernelChmod", "/data/s.bin", 0444) == 0 && status("/data/s.bin").mode == (kRegularKind | 0444));
    CHECK(fails(kEACCES, "sceKernelOpen", "/data/s.bin", kReadWrite, 0) && fails(kEACCES, "sceKernelTruncate", "/data/s.bin", int64_t(0)));
    CHECK(posix_fails(kEACCES, "access", "/data/s.bin", kMayWrite) && p("access", "/data/s.bin", kMayRead) == 0 && text_of("/data/s.bin").size() == 4096);
    CHECK(k("sceKernelFchmod", d, 0666) == 0 && p("access", "/data/s.bin", kMayRead | kMayWrite) == 0 &&
          posix_fails(kEACCES, "access", "/data/s.bin", kMayExecute));
    CHECK(p("access", "/data", kMayRead | kMayWrite | kMayExecute) == 0 && posix_fails(kEINVAL, "access", "/data", 8) &&
          posix_fails(kENOENT, "access", "/data/none", 0));
    CHECK(p("fchmod", d, 0444) == 0 && fails(kEBADF, "sceKernelFchmod", 700, 0666) && posix_fails(kENOENT, "chmod", "/data/none", 0666));
    closed(d);
    CHECK(fails(kEISDIR, "sceKernelTruncate", "/data", int64_t(0)) && fails(kENOENT, "sceKernelTruncate", "/data/none", int64_t(0)) &&
          posix_fails(kEINVAL, "truncate", "/data/s.bin", int64_t(-1)));
    CHECK(k("sceKernelUnlink", "/data/s.bin") == 0 && !there("/data/s.bin"));                                       // read-only as it is

    FileSystemStat f{};
    CHECK(p("statfs", "/app0/readme.txt", &f) == 0 && (f.flags & kMountReadOnly) && std::string(f.mounted_on) == "/app0" && f.free_blocks == 0);
    CHECK(p("statfs", "/data", &f) == 0 && !(f.flags & kMountReadOnly) && f.blocks > 0 && f.free_blocks > 0 && f.free_blocks <= f.blocks && f.name_max == 255);
    CHECK(posix_fails(kENOENT, "statfs", "/data/none", &f) && posix_fails(kEBADF, "fstatfs", 700, &f));
    CHECK(p<int64_t>("pathconf", "/data", 4) == 255 && p<int64_t>("pathconf", "/data", 5) == 1024 && posix_fails(kEINVAL, "pathconf", "/data", 99));
}

TEST_CASE(numbers) {
    const int32_t d = opened("/data/n.bin", kReadWrite | kCreate | kAppend);
    CHECK_EQ(d, 3);                                                      // the first after the console, and nothing before has left one open
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, "0123456789", uint64_t(10)), 10);
    const int32_t twin = k("sceKernelDup", d), other = opened("/data/n.bin");
    CHECK(twin == 4 && other == 5 && k<int64_t>("sceKernelLseek", d, int64_t(4), kFromStart) == 4);
    CHECK(k<int64_t>("sceKernelLseek", twin, int64_t(0), kFromHere) == 4 && k<int64_t>("sceKernelLseek", other, int64_t(0), kFromHere) == 0);
    int32_t left = 0;
    CHECK(p("ioctl", twin, uint64_t(kBytesToRead), &left) == 0 && left == 6 && p("ioctl", other, uint64_t(kBytesToRead), &left) == 0 && left == 10);
    CHECK(posix_fails(kENOTTY, "ioctl", d, uint64_t(0x40045432), &left) && posix_fails(kEBADF, "ioctl", 700, uint64_t(kBytesToRead), &left));

    CHECK_EQ(k("sceKernelFcntl", d, kGetFlags, int64_t(0)), kReadWrite | kAppend);
    CHECK(k("sceKernelFcntl", twin, kSetFlags, int64_t(kNonBlock | kWriteOnly)) == 0 &&
          k("sceKernelFcntl", d, kGetFlags, int64_t(0)) == (kReadWrite | kNonBlock));
    CHECK(k("sceKernelFcntl", d, kGetDescriptorFlags, int64_t(0)) == 0 && k("sceKernelFcntl", d, kSetDescriptorFlags, int64_t(1)) == 0);
    CHECK(k("sceKernelFcntl", d, kGetDescriptorFlags, int64_t(0)) == 1 && k("sceKernelFcntl", twin, kGetDescriptorFlags, int64_t(0)) == 0);
    CHECK(k("sceKernelFcntl", d, kDuplicate, int64_t(100)) == 100 && p("fcntl", d, kDuplicateCloseOnExec, int64_t(100)) == 101);
    CHECK(k("sceKernelFcntl", 101, kGetDescriptorFlags, int64_t(0)) == 1 && fails(kEINVAL, "sceKernelFcntl", d, kDuplicate, int64_t(1024)));
    CHECK(k("sceKernelDup2", other, 100) == 100 && k<int64_t>("sceKernelLseek", 100, int64_t(1), kFromStart) == 1 &&
          k<int64_t>("sceKernelLseek", other, int64_t(0), kFromHere) == 1);
    CHECK(p("dup2", d, d) == d && posix_fails(kEBADF, "dup2", 700, 5) && posix_fails(kEBADF, "dup2", d, 1024) && posix_fails(kEBADF, "dup2", d, -1));
    CHECK(fails(kEINVAL, "sceKernelFcntl", d, 99, int64_t(0)) && fails(kEBADF, "sceKernelFcntl", 700, kGetFlags, int64_t(0)) &&
          posix_fails(kEBADF, "dup", 700));
    closed(100), closed(101), closed(twin);
    CHECK(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere) == 4);  // the file is open as long as one number leads to it

    RecordLock lock{0, 0, 0, kWriteLock, kFromStart, 0};
    CHECK(k("sceKernelFcntl", d, kSetLock, reinterpret_cast<int64_t>(&lock)) == 0 &&
          fails(kEBADF, "sceKernelFcntl", other, kSetLock, reinterpret_cast<int64_t>(&lock)));
    CHECK(k("sceKernelFcntl", d, kGetLock, reinterpret_cast<int64_t>(&lock)) == 0 && lock.type == kNoLock);
    lock.type = 9;
    CHECK(fails(kEINVAL, "sceKernelFcntl", d, kSetLock, reinterpret_cast<int64_t>(&lock)) && fails(kEFAULT, "sceKernelFcntl", d, kSetLock, int64_t(0)));
    closed(other);

    for (int32_t n = 0; n < 3; ++n) CHECK(fails(kEPERM, "sceKernelClose", n) && p("isatty", n) == 1);
    services().set_errno(0);
    CHECK(p("isatty", d) == 0 && services().get_errno() == kENOTTY && p("isatty", 700) == 0 && services().get_errno() == kEBADF);
    // A title may lead its own output elsewhere, and back.
    const int32_t console = k("sceKernelDup", 1), file = opened("/data/out.txt", kWriteOnly | kCreate);
    CHECK(k("sceKernelDup2", file, 1) == 1 && k<int64_t>("sceKernelWrite", 1, "to the file", uint64_t(11)) == 11 && k("sceKernelDup2", console, 1) == 1);
    closed(console), closed(file);
    CHECK(text_of("/data/out.txt") == "to the file" && p("isatty", 1) == 1 && k("sceKernelUnlink", "/data/out.txt") == 0);

    int32_t last = d, next = 0;
    while ((next = k("sceKernelDup", d)) >= 0) { CHECK_EQ(next, last + 1); last = next; }
    CHECK(last == 1023 && next == kernel_error(kEMFILE) && fails(kEMFILE, "sceKernelOpen", "/data/n.bin", 0, 0) && posix_fails(kEMFILE, "dup", d));
    static int gone = 0;
    Descriptor box;
    box.close = [](void*) { ++gone; };
    CHECK(services().add_descriptor(box) == -kEMFILE && gone == 0);      // the other part still has it
    closed(500);
    CHECK_EQ(opened("/data/n.bin"), 500);                                // the lowest that is free
    for (int32_t n = d; n < 1024; ++n) closed(n);
    CHECK_EQ(k("sceKernelUnlink", "/data/n.bin"), 0);
}

TEST_CASE(devices) {
    uint8_t bytes[64];
    std::memset(bytes, 1, sizeof bytes);
    int32_t d = opened("/dev/null", kReadWrite);
    CHECK(k<int64_t>("sceKernelRead", d, bytes, uint64_t(64)) == 0 && k<int64_t>("sceKernelWrite", d, bytes, uint64_t(64)) == 64);
    CHECK(k<int64_t>("sceKernelLseek", d, int64_t(100), kFromStart) == 0 && fails(kEINVAL, "sceKernelFtruncate", d, int64_t(0)));
    closed(d);
    d = opened("/dev/zero");
    CHECK(k<int64_t>("sceKernelRead", d, bytes, uint64_t(63)) == 63 && std::count(bytes, bytes + 64, 0) == 63 && bytes[63] == 1);
    closed(d);
    for (const char* name : {"/dev/urandom", "/dev/random", "/dev/srandom"}) {
        d = opened(name);
        uint64_t some[32] = {};
        CHECK(k<int64_t>("sceKernelRead", d, some, uint64_t(sizeof some)) == int64_t(sizeof some));
        CHECK(std::set<uint64_t>(std::begin(some), std::end(some)).size() == 32);                                  // 64 bits do not come twice
        closed(d);
    }
    d = opened("/dev/rng");
    struct { int32_t result; uint8_t bytes[64]; } answer = {-1, {}};
    CHECK(p("ioctl", d, uint64_t(kRandomBytes), &answer) == 0 && answer.result == 0 && std::count(answer.bytes, answer.bytes + 64, 0) < 20);
    closed(d);
    CHECK(fails(kENOENT, "sceKernelOpen", "/dev/none", 0, 0) && fails(kENOTDIR, "sceKernelOpen", "/dev/null/a", 0, 0) &&
          fails(kEPERM, "sceKernelUnlink", "/dev"));

    // What is written to the console comes out in NUE's log, line by line.
    static std::vector<std::string> lines;
    nue_log_sink_desc sink{};
    sink.struct_size = sizeof sink;
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.callback = [](void*, const nue_log_record* r) { if (!std::strcmp(r->tag, "title")) lines.push_back(r->message); };
    nue_log_sink_id id = 0;
    CHECK(nue_log_add_sink(&sink, &id) == NUE_OK);
    const Iovec pieces[] = {{const_cast<char*>("world\r\nse"), 9}, {const_cast<char*>("cond\n\nthird"), 11}};
    CHECK(k<int64_t>("sceKernelWrite", 1, "hello ", uint64_t(6)) == 6 && lines.empty() && p<int64_t>("writev", 2, pieces, 2) == 20);
    d = opened("/dev/stdout", kWriteOnly);
    CHECK(k<int64_t>("sceKernelWrite", d, "\n", uint64_t(1)) == 1 && (lines == std::vector<std::string>{"hello world", "second", "", "third"}));
    CHECK(p("isatty", d) == 1 && k<int64_t>("sceKernelRead", 0, bytes, uint64_t(1)) == 0);
    closed(d);
    CHECK_EQ(k<int64_t>("sceKernelWrite", 1, "still open\n", uint64_t(11)), 11);
    CHECK(lines.size() == 5 && nue_log_remove_sink(id) == NUE_OK);
}

TEST_CASE(mounts_that_come_and_go) {
    const std::string saves = utf8(g_folder / "saves");
    CHECK(system::add_mount("/savedata0", saves + "/one/", true) == 0 && names_in("/").count("savedata0"));
    put("/savedata0/slot.dat", "one");
    CHECK(host_text(g_folder / "saves" / "one" / "slot.dat") == "one" && fails(kENOENT, "sceKernelOpen", "/savedata00/slot.dat", 0, 0));
    const int32_t d = opened("/savedata0/slot.dat");
    CHECK(system::remove_mount("/savedata0") == kEBUSY && there("/savedata0/slot.dat"));
    // Another one in its place.
    CHECK(system::add_mount("/SaveData0/", saves + "/two", true) == 0 && names_in("/savedata0").empty());
    char text[4] = {};
    // What is open stays so.
    CHECK(k<int64_t>("sceKernelRead", d, text, uint64_t(3)) == 3 && std::string(text) == "one");
    closed(d);
    CHECK(system::remove_mount("/savedata0") == 0 && !there("/savedata0") && system::remove_mount("/savedata0") == kENOENT);
    CHECK(system::add_mount("/savedata0", saves + "/one", false) == 0 && text_of("/savedata0/slot.dat") == "one" &&
          fails(kEROFS, "sceKernelUnlink", "/savedata0/slot.dat"));
    const int32_t still = opened("/savedata0/slot.dat");
    CHECK(system::remove_mount("/savedata0", true) == 0 && k<int64_t>("sceKernelRead", still, text, uint64_t(3)) == 3);
    closed(still);
    CHECK(system::add_mount("", saves, true) == kEINVAL && system::add_mount("savedata0", saves, true) == kEINVAL &&
          system::add_mount("/savedata0", "", true) == kEINVAL);

    CHECK(system::add_mount("/data/inside", saves + "/three", true) == 0 && names_in("/data").count("inside"));      // one in another
    put("/data/x", "x");
    CHECK(fails(kEXDEV, "sceKernelRename", "/data/x", "/data/inside/x") && fails(kEBUSY, "sceKernelRmdir", "/data/inside"));
    put("/data/inside/y", "y");
    CHECK(fs::exists(g_folder / "saves" / "three" / "y") && !fs::exists(g_folder / "data" / "inside") && system::remove_mount("/data/inside") == 0);
    CHECK(!there("/data/inside/y") && k("sceKernelUnlink", "/data/x") == 0);
}

TEST_CASE(shown_in_memory) {                                             // mmap is another package's, over the functions of this one
    put("/data/map.bin", std::string(20'000, 'm'));
    const int32_t d = opened("/data/map.bin", kReadWrite);
    uint64_t at = 0;
    CHECK_EQ(k("sceKernelMmap", uint64_t(0), uint64_t(32768), 3, 1, d, int64_t(0), &at), 0);
    closed(d);                                                           // the view stays
    if (!at) return;
    char* const shown = reinterpret_cast<char*>(static_cast<uintptr_t>(at));
    CHECK(shown[0] == 'm' && shown[19'999] == 'm' && shown[20'000] == 0);
    std::memcpy(shown + 16'500, "written", 7);
    CHECK_EQ(k("sceKernelMunmap", at, uint64_t(32768)), 0);
    const std::string text = host_text(g_folder / "data" / "map.bin");
    CHECK(text.size() == 20'000 && text.substr(16'499, 9) == "mwrittenm" && k("sceKernelUnlink", "/data/map.bin") == 0);
}

TEST_CASE(from_many_threads) {
    constexpr int kThreads = 8, kTurns = 250;
    const int32_t numbers = opened("/app0/numbers.bin");                 // 0, 1, 2 ... of 32 bits: whoever reads next gets the next one
    std::vector<std::atomic<int>> seen(kThreads * kTurns);
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) threads.emplace_back([&, t] {
        const int32_t log = k("sceKernelOpen", "/data/log.txt", kWriteOnly | kCreate | kAppend, 0666), ocean = k("sceKernelOpen", "/big/ocean.bin", 0, 0);
        for (int i = 0; i < kTurns; ++i) {
            uint32_t number = ~0u;
            if (k<int64_t>("sceKernelRead", numbers, &number, uint64_t(4)) != 4 || number >= seen.size()) ++wrong; else ++seen[number];
            char line[17];
            std::snprintf(line, sizeof line, "thread %d: %05d\n", t, i);
            if (k<int64_t>("sceKernelWrite", log, line, uint64_t(16)) != 16) ++wrong;
            uint64_t word = 0;
            const int64_t place = (int64_t(t) << 29) + i * 8;
            if (k<int64_t>("sceKernelPread", ocean, &word, uint64_t(8), place) != 8 || word != uint64_t(place)) ++wrong;
            const std::string own = "/temp0/" + std::to_string(t) + "_" + std::to_string(i % 5);
            const int32_t d = k("sceKernelOpen", own.c_str(), kReadWrite | kCreate | kExclusive, 0666);
            if (d < 3 || k<int64_t>("sceKernelWrite", d, line, uint64_t(16)) != 16 || k("sceKernelClose", d) != 0) ++wrong;
            if (k("sceKernelUnlink", own.c_str()) != 0) ++wrong;
        }
        if (k("sceKernelClose", log) != 0 || k("sceKernelClose", ocean) != 0) ++wrong;
    });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0);
    CHECK(std::all_of(seen.begin(), seen.end(), [](const std::atomic<int>& n) { return n == 1; }));
    const std::string text = host_text(g_folder / "data" / "log.txt");
    CHECK_EQ(text.size(), size_t(kThreads * kTurns * 16));
    std::set<std::string> lines;
    for (size_t i = 0; i + 16 <= text.size(); i += 16) lines.insert(text.substr(i, 16));
    // None was written over another.
    CHECK(lines.size() == size_t(kThreads * kTurns) && lines.count("thread 7: 00249\n") && names_in("/temp0").empty());
    closed(numbers);
    CHECK_EQ(k("sceKernelUnlink", "/data/log.txt"), 0);
}

namespace {

// A file of 6 GiB and five bytes, in which every eight bytes hold their own place.
constexpr uint64_t kOcean = (uint64_t(6) << 30) + 5;
nue_vfs_provider_ops ocean() {
    nue_vfs_provider_ops ops{};
    ops.struct_size = sizeof ops;
    ops.stat = [](void*, const char* path, nue_stat* out) -> nue_result {
        const bool root = !*path;
        if (!root && folded(path) != "ocean.bin") return NUE_ERR_NOT_FOUND;
        out->kind = root ? NUE_ENTRY_DIRECTORY : NUE_ENTRY_FILE;
        out->size = root ? 0 : kOcean;
        return NUE_OK;
    };
    ops.open = [](void*, const char* path, void** file, uint64_t* size) -> nue_result {
        static int one;
        *file = &one;
        *size = kOcean;
        return folded(path) == "ocean.bin" ? NUE_OK : NUE_ERR_NOT_FOUND;
    };
    ops.read_at = [](void*, void*, uint64_t offset, void* to, size_t size, size_t* out) -> nue_result {
        const size_t n = offset < kOcean ? size_t(std::min<uint64_t>(size, kOcean - offset)) : 0;
        for (size_t i = 0; i < n; ++i) static_cast<uint8_t*>(to)[i] = uint8_t(((offset + i) & ~uint64_t(7)) >> ((offset + i) % 8 * 8));
        *out = n;
        return NUE_OK;
    };
    ops.close = [](void*, void*) {};
    ops.list = [](void*, const char*, nue_dir_callback callback, void* user) -> nue_result {
        nue_dir_entry e{};
        e.struct_size = sizeof e;
        e.name = "ocean.bin";
        e.kind = NUE_ENTRY_FILE;
        e.size = kOcean;
        callback(user, &e);
        return NUE_OK;
    };
    return ops;
}

}  // namespace

TEST_MAIN_BEGIN
    // A name with a space and a letter that is not ASCII: folders of this machine are UTF-8 for the layer.
    const std::string name = "nue ps4 \xC3\xB1 " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    g_folder = fs::temp_directory_path() / fs::path(std::u8string(name.begin(), name.end()));
    host_file(g_folder / "app" / "readme.txt", "read me");
    host_file(g_folder / "app" / "levels" / "one.bin", "level one");
    std::string counted;
    for (uint32_t i = 0; i < 2000; ++i) counted.append(reinterpret_cast<const char*>(&i), 4);
    host_file(g_folder / "app" / "numbers.bin", counted);
    host_file(g_folder / "secret.txt", "secret");
    const std::string more = utf8(g_folder / "more");
    nue_mount_desc mount{};
    mount.struct_size = sizeof mount;
    mount.root = "ps4test";
    mount.native_path = more.c_str();
    mount.flags = NUE_MOUNT_CREATE_DIRECTORY;
    CHECK_EQ(nue_vfs_mount(&mount), NUE_OK);
    const nue_vfs_provider_ops ops = ocean();
    CHECK_EQ(nue_vfs_mount_provider("ps4testbig", "ocean", &ops, nullptr, 0), NUE_OK);
    SystemConfig config;
    config.roots = {{"/app0", utf8(g_folder / "app") + "/", false}, {"/data", utf8(g_folder / "data") + "/", true}, {"/temp0", utf8(g_folder / "temp"), true},
                    {"/download0", "ps4test:download/", true}, {"/big", "ps4testbig:", false}};
    add_system(config);
    RUN(opening);
    RUN(reading_and_writing);
    RUN(offsets_of_64_bits);
    RUN(names_in_another_case);
    RUN(paths);
    RUN(roots_that_are_only_read);
    RUN(making_and_removing);
    RUN(directories);
    RUN(what_is_told_of_a_file);
    RUN(numbers);
    RUN(devices);
    RUN(mounts_that_come_and_go);
    RUN(shown_in_memory);
    RUN(from_many_threads);
    CHECK_EQ(opened("/app0/readme.txt"), 3);                             // nothing was left open
    closed(3);
    std::error_code error;
    fs::remove_all(g_folder, error);
    CHECK(!error);
TEST_MAIN_END
