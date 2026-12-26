// One script, two systems: the layer's functions and the ones of the Windows this test runs on. Each prints what it sees to a log; the logs must be equal.
#pragma once
#define _CRT_SECURE_NO_WARNINGS
#include "kernel/api.hpp"
#include "nue_legacy/xone/loader.hpp"
#include "guest.hpp"
#include "nue_test.h"

#include "recorded.hpp"

#include <chrono>
#include <cstdarg>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace both {
namespace layer = nue::legacy::xone::kernel;
using namespace nue::legacy::xone;

struct Any {                                                // converts to whatever each declaration calls the same thing
    uint64_t v = 0;
    template <class T> Any(T x) {
        if constexpr (std::is_same_v<T, std::nullptr_t>) v = 0;
        else if constexpr (std::is_pointer_v<T>) v = reinterpret_cast<uint64_t>(x);
        else v = uint64_t(x);
    }
    template <class T> operator T() const { if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(v); else if constexpr (std::is_same_v<T, LARGE_INTEGER>) { LARGE_INTEGER x; x.QuadPart = LONGLONG(v); return x; } else return static_cast<T>(v); }
};
template <class F> uint64_t result(F&& f) {
    if constexpr (std::is_void_v<decltype(f())>) { f(); return 0; }
    else { auto r = f(); if constexpr (std::is_pointer_v<decltype(r)>) return reinterpret_cast<uint64_t>(r); else return uint64_t(r); }
}

struct Script { uint32_t (*body)(void*); void* argument; };
inline uint32_t run_script(X64Context&, Script* s) { return s->body(s->argument); }
#if defined(_WIN32)
inline DWORD WINAPI run_real(void* p) { auto* s = static_cast<Script*>(p); return s->body(s->argument); }
inline void WINAPI run_real_fiber(void* p) { run_real(p); }
#endif

#define BOTH_SAME(X) \
    X(ExitThread) X(GetCurrentThreadId) X(GetCurrentThread) X(GetExitCodeThread) X(ResumeThread) X(SuspendThread) X(SetThreadPriority) X(GetThreadPriority) X(SetThreadAffinityMask) \
    X(GetThreadTimes) X(OpenThread) X(GetThreadId) X(SleepEx) X(Sleep) X(SwitchToThread) X(TlsAlloc) X(TlsFree) X(TlsGetValue) X(TlsSetValue) X(ConvertThreadToFiber) X(ConvertFiberToThread) \
    X(DeleteFiber) X(SwitchToFiber) X(CreateEventExW) X(CreateEventW) X(CreateEventA) X(SetEvent) X(ResetEvent) X(CreateMutexW) X(CreateMutexExW) X(ReleaseMutex) \
    X(CreateSemaphoreExW) X(ReleaseSemaphore) X(WaitForSingleObject) X(WaitForSingleObjectEx) X(WaitForMultipleObjects) X(WaitForMultipleObjectsEx) X(CloseHandle) \
    X(InitializeCriticalSectionAndSpinCount) X(InitializeCriticalSection) X(DeleteCriticalSection) X(EnterCriticalSection) X(TryEnterCriticalSection) X(LeaveCriticalSection) \
    X(InitializeSRWLock) X(AcquireSRWLockExclusive) X(TryAcquireSRWLockExclusive) X(ReleaseSRWLockExclusive) X(AcquireSRWLockShared) X(TryAcquireSRWLockShared) X(ReleaseSRWLockShared) \
    X(InitializeConditionVariable) X(SleepConditionVariableCS) X(SleepConditionVariableSRW) X(WakeConditionVariable) X(WakeAllConditionVariable) \
    X(CreateIoCompletionPort) X(GetQueuedCompletionStatus) X(PostQueuedCompletionStatus) X(VirtualAlloc) X(VirtualFree) X(VirtualProtect) X(VirtualQuery) \
    X(GetProcessHeap) X(HeapAlloc) X(HeapReAlloc) X(HeapFree) X(HeapSize) \
    X(CreateFileW) X(CreateFileA) X(CreateFile2) X(ReadFile) X(WriteFile) X(GetOverlappedResult) X(GetOverlappedResultEx) X(FlushFileBuffers) X(SetEndOfFile) X(GetFileSizeEx) \
    X(SetFilePointerEx) X(SetFilePointer) X(GetFileInformationByHandleEx) X(GetFileAttributesExW) X(GetFileAttributesExA) X(DeleteFileW) X(CreateDirectoryW) X(RemoveDirectoryW) X(MoveFileExW) \
    X(GetDiskFreeSpaceExW) X(FindFirstFileExW) X(FindFirstFileExA) X(FindNextFileW) X(FindNextFileA) X(FindClose) \
    X(SystemTimeToFileTime) X(FileTimeToSystemTime) X(FileTimeToLocalFileTime) X(CompareFileTime) X(GetSystemTime) X(GetSystemTimeAsFileTime) X(QueryPerformanceCounter) X(QueryPerformanceFrequency) \
    X(MultiByteToWideChar) X(WideCharToMultiByte) X(LocaleNameToLCID) X(GetLastError) X(SetLastError) X(EncodePointer) X(DecodePointer)

struct Layer {
    static constexpr const char* kName = "layer";
#define X(name) template <class... A> static uint64_t name(A... a) { return result([&] { return layer::name(Any(a)...); }); }
    BOTH_SAME(X)
#undef X
    static uint64_t thread(Script* s, uint32_t flags = 0, uint32_t* id = nullptr) { return layer::CreateThread(nullptr, 0, host<&run_script>("script"), reinterpret_cast<uint64_t>(s), flags, id); }
    static uint64_t fiber(Script* s) { return layer::CreateFiber(0x20000, host<&run_script>("script"), reinterpret_cast<uint64_t>(s)); }
    static int64_t copy(const char16_t* a, const char16_t* b, const void* p) { return layer::CopyFile2(current(), a, b, p); }
    static std::u16string path(const std::string& s) { return layer::utf16("T:\\" + s); }
};
inline std::string g_real_root;
#if defined(_WIN32)
struct Real {
    static constexpr const char* kName = "Windows";
#define X(name) template <class... A> static uint64_t name(A... a) { return result([&] { return ::name(Any(a)...); }); }
    BOTH_SAME(X)
#undef X
    static uint64_t thread(Script* s, uint32_t flags = 0, uint32_t* id = nullptr) { return reinterpret_cast<uint64_t>(::CreateThread(nullptr, 0, run_real, s, flags, reinterpret_cast<DWORD*>(id))); }
    static uint64_t fiber(Script* s) { return reinterpret_cast<uint64_t>(::CreateFiber(0x20000, run_real_fiber, s)); }
    static int64_t copy(const char16_t* a, const char16_t* b, const void* p) { return int32_t(::CopyFile2(reinterpret_cast<PCWSTR>(a), reinterpret_cast<PCWSTR>(b), static_cast<COPYFILE2_EXTENDED_PARAMETERS*>(const_cast<void*>(p)))); }
    static std::u16string path(const std::string& s) { return layer::utf16(g_real_root + s); }
};
#else
struct Real;                                                // only its recorded results are here (recorded.hpp)
#endif

struct Log {
    std::vector<std::string> lines;
    bool live = false;                                      // NUE_XONE_LIVE: to see where a script stops
    void operator()(const char* format, ...) {
        char text[2048];
        va_list a;
        va_start(a, format);
        std::vsnprintf(text, sizeof text, format, a);
        va_end(a);
        if (live) std::printf("    %s\n", text);
        lines.push_back(text);
    }
};
struct Line { template <class... A> Line(Log& log, const char* format, A... a) { log(format, a...); } };       // Line{log, "...", f(), g()}: braces make f run before g
template <class First = Layer, class Second = Real, class Run> void compare(const char* name, Run run) {
    Log a, b;
    a.live = std::getenv("NUE_XONE_LIVE") != nullptr;
    b.live = a.live;
    run.template operator()<First>(a);
    other_side<Second>(name, run, b);
    bool same = a.lines.size() == b.lines.size();
    for (size_t i = 0; i < std::min(a.lines.size(), b.lines.size()); ++i) {
        ++nue_test::checks();
        if (a.lines[i] != b.lines[i]) { same = false; ++nue_test::failures(); std::printf("  FAIL %s line %zu:\n    layer:   %s\n    Windows: %s\n", name, i, a.lines[i].c_str(), b.lines[i].c_str()); }
    }
    if (a.lines.size() != b.lines.size()) { ++nue_test::failures(); std::printf("  FAIL %s: %zu lines and %zu\n", name, a.lines.size(), b.lines.size()); }
    std::printf("[ test] %s: %zu results %s\n", name, a.lines.size(), same ? "equal" : "DIFFERENT");
}
#define COMPARE(name) compare(#name, []<class S>(Log& log) { name<S>(log); })

template <class S> uint32_t failed(uint64_t r) { return uint32_t(r) ? 0 : uint32_t(S::GetLastError()); }        // 0, or why a BOOL function failed

// Two folders with the same name inside, one per system.
struct Folders {
    std::filesystem::path root;
    explicit Folders(const char* name) {
        root = std::filesystem::temp_directory_path() / ("nue_xone_" + std::string(name) + "_" + std::to_string(::GetCurrentProcessId()));
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "layer" / "x");
        std::filesystem::create_directories(root / "real" / "x");
        SystemConfig c;
        c.drives = {{'G', (root / "layer").generic_string() + "/x/", false}, {'T', (root / "layer").generic_string() + "/x/", true}};
        configure(c);
        g_real_root = (root / "real" / "x").string() + "\\";
    }
    ~Folders() { std::error_code e; std::filesystem::remove_all(root, e); }
};

}  // namespace both
