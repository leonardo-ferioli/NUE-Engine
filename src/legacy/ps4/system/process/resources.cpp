// How much of everything the process may have: sysconf, the limits, what it has used.
#include "process/functions.hpp"

#include "threads/pthread.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4::system::process {
namespace {

constexpr int64_t kNoLimit = INT64_MAX;
enum Resource : int32_t { kCpuTime = 0, kFileSize = 1, kDataSize = 2, kStackSize = 3, kCoreSize = 4, kLastResource = 12, kOpenFiles = 8 };

}  // namespace

int32_t getdtablesize() { return kMaxDescriptorsOfProcess; }

// FreeBSD's numbers, which are not the host's.
int64_t sysconf(int32_t what) {
    switch (what) {
    case 1: return 262144;                                                  // the arguments of a program, in bytes
    case 2: return 1;                                                       // processes of the user
    case 3: return 128;                                                     // clock ticks a second
    case 4: return 1023;                                                    // groups
    case 5: return kMaxDescriptorsOfProcess;                                // files
    case 6: case 7: return 1;                                               // job control, saved user numbers
    case 8: return 200112;                                                  // the POSIX that it follows; what of it there is, in the lines below
    case 28: case 29: case 35: case 37: case 39: case 41: return 200112;    // asynchronous files, mapped files, priorities, semaphores, shared memory, timers
    case 36: return 200112;                                                 // signals that queue
    case 47: return 16384;                                                  // a page
    case 49: return -1;                                                     // semaphores: no limit
    case 50: return INT32_MAX;                                              // the value of one
    case 56: return 1024;                                                   // pieces of readv
    case 57: case 58: return 8;                                             // processors
    case 88: return 256;                                                    // keys of a thread
    case 93: return 16384;                                                  // the smallest stack
    case 94: return -1;                                                     // threads: no limit
    case 96: return 200112;                                                 // threads
    case 121: return int64_t(8) << 30 >> 14;                                // pages of memory
    default: return posix_error(kEINVAL);
    }
}

int32_t getrlimit(int32_t which, ResourceLimit* out) {
    if (which < 0 || which > kLastResource) return posix_error(kEINVAL);
    if (!out) return posix_error(kEFAULT);
    switch (which) {
    case kStackSize: { const int64_t bytes = int64_t(self().stack_bytes); *out = {bytes, bytes}; break; }
    case kCoreSize: *out = {0, 0}; break;
    case kOpenFiles: *out = {kMaxDescriptorsOfProcess, kMaxDescriptorsOfProcess}; break;
    default: *out = {kNoLimit, kNoLimit}; break;
    }
    return 0;
}
int32_t setrlimit(int32_t which, const ResourceLimit* limit) {
    if (which < 0 || which > kLastResource) return posix_error(kEINVAL);
    return limit ? 0 : posix_error(kEFAULT);
}

// Of the sixteen numbers only the first: the time, as if the process had always one processor and the kernel none.
int32_t getrusage(int32_t who, int64_t* out) {
    if (who < -1 || who > 1) return posix_error(kEINVAL);
    if (!out) return posix_error(kEFAULT);
    std::fill_n(out, 18, 0);
    const uint64_t us = who == -1 ? 0 : services().process_time_us();
    out[0] = int64_t(us / 1'000'000);
    out[1] = int64_t(us % 1'000'000);
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
