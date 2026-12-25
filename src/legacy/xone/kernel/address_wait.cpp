#include "kernel/address_wait.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
namespace nue::legacy::xone::kernel {
bool wait_address(const std::atomic<int32_t>& word, int32_t seen, int64_t timeout_ns) {
    const DWORD ms = timeout_ns < 0 ? INFINITE : DWORD((timeout_ns + 999'999) / 1'000'000);
    return WaitOnAddress(const_cast<std::atomic<int32_t>*>(&word), &seen, 4, ms) || GetLastError() != ERROR_TIMEOUT;
}
void wake_one(const std::atomic<int32_t>& word) { WakeByAddressSingle(const_cast<std::atomic<int32_t>*>(&word)); }
void wake_all(const std::atomic<int32_t>& word) { WakeByAddressAll(const_cast<std::atomic<int32_t>*>(&word)); }
}  // namespace nue::legacy::xone::kernel

#elif defined(__linux__)
#include <cerrno>
#include <climits>
#include <ctime>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
namespace nue::legacy::xone::kernel {
static long futex(const std::atomic<int32_t>& word, int operation, int32_t value, const timespec* timeout) { return syscall(SYS_futex, &word, operation | FUTEX_PRIVATE_FLAG, value, timeout, nullptr, 0); }
bool wait_address(const std::atomic<int32_t>& word, int32_t seen, int64_t timeout_ns) {
    const timespec t{time_t(timeout_ns / 1'000'000'000), long(timeout_ns % 1'000'000'000)};
    return futex(word, FUTEX_WAIT, seen, timeout_ns < 0 ? nullptr : &t) == 0 || errno != ETIMEDOUT;
}
void wake_one(const std::atomic<int32_t>& word) { futex(word, FUTEX_WAKE, 1, nullptr); }
void wake_all(const std::atomic<int32_t>& word) { futex(word, FUTEX_WAKE, INT_MAX, nullptr); }
}  // namespace nue::legacy::xone::kernel

#else
#include <condition_variable>
#include <mutex>
namespace nue::legacy::xone::kernel {
namespace { struct Bucket { std::mutex mutex; std::condition_variable changed; }; Bucket g_buckets[64]; Bucket& bucket(const void* p) { return g_buckets[(reinterpret_cast<uintptr_t>(p) >> 3) % 64]; } }
bool wait_address(const std::atomic<int32_t>& word, int32_t seen, int64_t timeout_ns) {
    Bucket& b = bucket(&word);
    std::unique_lock lock(b.mutex);
    if (word.load() != seen) return true;
    if (timeout_ns < 0) { b.changed.wait(lock); return true; }
    return b.changed.wait_for(lock, std::chrono::nanoseconds(timeout_ns)) == std::cv_status::no_timeout;
}
void wake_all(const std::atomic<int32_t>& word) { Bucket& b = bucket(&word); { std::lock_guard lock(b.mutex); } b.changed.notify_all(); }
void wake_one(const std::atomic<int32_t>& word) { wake_all(word); }     // a bucket is shared: the right one must hear it
}  // namespace nue::legacy::xone::kernel
#endif
