#include "peek.hpp"

#include <cstring>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace nue::legacy::arm::a64_run {

// The system copies the bytes and says when it cannot. There is no call for that on Linux, Android and macOS alike, but a pipe that takes bytes from bad memory gives an
// error, and gives good ones back.
#if defined(_WIN32)
Peek::Peek() {}
Peek::~Peek() {}
bool Peek::read(uint64_t address, void* to, size_t bytes) const {
    uint8_t copy[512];
    SIZE_T done = 0;
    if (bytes > sizeof copy || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(uintptr_t(address)), copy, bytes, &done) || done != bytes) return false;
    std::memcpy(to, copy, bytes);
    return true;
}
#else
Peek::Peek() {
    if (pipe(pipe_) != 0) { pipe_[0] = pipe_[1] = -1; return; }
    for (const int end : pipe_) fcntl(end, F_SETFD, FD_CLOEXEC);
}
Peek::~Peek() { for (const int end : pipe_) if (end >= 0) close(end); }
bool Peek::read(uint64_t address, void* to, size_t bytes) const {
    uint8_t copy[512];
    if (pipe_[0] < 0 || bytes > sizeof copy) return false;
    ssize_t went, came;
    do went = ::write(pipe_[1], reinterpret_cast<const void*>(uintptr_t(address)), bytes); while (went < 0 && errno == EINTR);
    if (went <= 0) return false;
    do came = ::read(pipe_[0], copy, size_t(went)); while (came < 0 && errno == EINTR);              // also when only a part went: the pipe is empty again
    if (came != ssize_t(bytes)) return false;
    std::memcpy(to, copy, bytes);
    return true;
}
#endif

}  // namespace nue::legacy::arm::a64_run
