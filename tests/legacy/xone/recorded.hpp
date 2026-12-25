// The other side of a comparison. On Windows: the real library, now. Elsewhere: what it said on Windows, from a folder that a run there wrote.
//   Windows:    NUE_XONE_RECORD=<folder> <test>         writes <folder>/<script>.txt
//   elsewhere:  NUE_XONE_RECORDED=<folder> <test>       compares with it; without the folder the test is skipped (exit code 77)
#pragma once
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#include <cstdint>
using HMODULE = void*;
using DWORD = uint32_t;
struct LARGE_INTEGER { long long QuadPart; };
using LONGLONG = long long;
inline uint32_t GetCurrentProcessId() { return uint32_t(::getpid()); }
enum : uint32_t {
    INFINITE = 0xFFFFFFFF, MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_DECOMMIT = 0x4000, MEM_RELEASE = 0x8000, MEM_TOP_DOWN = 0x100000, PAGE_READONLY = 2, PAGE_READWRITE = 4,
    GENERIC_READ = 0x80000000, GENERIC_WRITE = 0x40000000, FILE_APPEND_DATA = 4, FILE_ATTRIBUTE_NORMAL = 0x80, FILE_BEGIN = 0, FILE_CURRENT = 1, FILE_END = 2, ERROR_IO_PENDING = 997,
    CREATE_NEW = 1, CREATE_ALWAYS = 2, OPEN_EXISTING = 3, OPEN_ALWAYS = 4, TRUNCATE_EXISTING = 5,
};
#endif

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace both {
inline std::string one_line(const std::string& s) { std::string r; for (char c : s) if (c == '\n') r += "\\n"; else if (c == '\r') r += "\\r"; else if (c == '\\') r += "\\\\"; else r += c; return r; }
inline std::string whole(const std::string& s) { std::string r; for (size_t i = 0; i < s.size(); ++i) if (s[i] == '\\' && i + 1 < s.size()) { ++i; r += s[i] == 'n' ? '\n' : s[i] == 'r' ? '\r' : s[i]; } else r += s[i]; return r; }

template <class Second, class Log, class Run> void other_side(const char* name, Run& run, Log& log) {
#if defined(_WIN32)
    run.template operator()<Second>(log);
    if (const char* folder = std::getenv("NUE_XONE_RECORD")) {
        std::ofstream f(std::string(folder) + "/" + name + ".txt", std::ios::binary);
        for (const std::string& l : log.lines) f << one_line(l) << '\n';
        if (!f) { std::printf("cannot write to %s\n", folder); std::exit(1); }
    }
#else
    const char* folder = std::getenv("NUE_XONE_RECORDED");
    if (!folder) { std::printf("skipped: NUE_XONE_RECORDED does not say where the results of Windows are\n"); std::exit(77); }
    std::ifstream f(std::string(folder) + "/" + name + ".txt", std::ios::binary);
    if (!f) { std::printf("  FAIL %s/%s.txt is not there\n", folder, name); std::exit(1); }
    for (std::string l; std::getline(f, l);) log.lines.push_back(whole(l));
#endif
}
}  // namespace both
