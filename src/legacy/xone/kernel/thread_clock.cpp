#include "kernel/thread_clock.hpp"
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif
namespace nue::legacy::xone::kernel {
#if defined(_WIN32)
void ThreadClock::start() { DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &handle_, 0, FALSE, DUPLICATE_SAME_ACCESS); start_ = read(); }
int64_t ThreadClock::read() const {
    FILETIME a, b, k, u;
    if (!GetThreadTimes(handle_, &a, &b, &k, &u)) return 0;
    return ((int64_t(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (int64_t(u.dwHighDateTime) << 32 | u.dwLowDateTime)) * 100;
}
static void release(void* handle) { CloseHandle(handle); }
#else
void ThreadClock::start() { clockid_t id; if (pthread_getcpuclockid(pthread_self(), &id) == 0) handle_ = reinterpret_cast<void*>(intptr_t(id) + 1); start_ = read(); }
int64_t ThreadClock::read() const {
    timespec t{};
    if (!handle_ || clock_gettime(clockid_t(reinterpret_cast<intptr_t>(handle_) - 1), &t) != 0) return 0;
    return int64_t(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}
static void release(void*) {}
#endif
void ThreadClock::stop() { if (handle_) { total_ = read() - start_; release(handle_); handle_ = nullptr; } }
ThreadClock::~ThreadClock() { if (handle_) release(handle_); }
int64_t ThreadClock::ns() const { return handle_ ? read() - start_ : total_; }
}  // namespace nue::legacy::xone::kernel
