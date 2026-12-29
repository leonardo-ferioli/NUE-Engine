// The functions a title calls, by the files that have them. Those called sceKernel... answer a kernel error, those with POSIX names -1 and errno; both are
// the same function inside.
#pragma once
#include "files/file.hpp"
#include "files/types.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::ps4::system::files {

// What the functions inside answer (file.hpp), as the title sees it.
inline int32_t kernel(int64_t result) { return result < 0 ? kernel_error(int32_t(-result)) : int32_t(result); }
inline int64_t kernel_count(int64_t result) { return result < 0 ? int64_t(kernel_error(int32_t(-result))) : result; }
inline int32_t posix(int64_t result) { return result < 0 ? posix_error(int32_t(-result)) : int32_t(result); }
inline int64_t posix_count(int64_t result) { return result < 0 ? int64_t(posix_error(int32_t(-result))) : result; }

void log_once(const std::string& what);                                  // control.cpp: something that a title asked for and the layer does not have

// ---- open.cpp
int32_t sceKernelOpen(const char* path, int32_t flags, uint32_t mode);
int32_t sceKernelClose(int32_t d);
int32_t open(const char* path, int32_t flags, uint32_t mode);
int32_t openat(int32_t folder, const char* path, int32_t flags, uint32_t mode);
int32_t creat(const char* path, uint32_t mode);
int32_t close(int32_t d);

// ---- transfer.cpp
enum class Way : uint8_t { Read, Write };
int64_t transfer(const FileRef& file, Way way, const Iovec* pieces, int32_t count, int64_t offset);              // checks everything; `offset`: or kHere
int64_t sceKernelRead(int32_t d, void* to, uint64_t bytes);
int64_t sceKernelWrite(int32_t d, const void* from, uint64_t bytes);
int64_t sceKernelPread(int32_t d, void* to, uint64_t bytes, int64_t offset);
int64_t sceKernelPwrite(int32_t d, const void* from, uint64_t bytes, int64_t offset);
int64_t sceKernelReadv(int32_t d, const Iovec* pieces, int32_t count);
int64_t sceKernelWritev(int32_t d, const Iovec* pieces, int32_t count);
int64_t sceKernelPreadv(int32_t d, const Iovec* pieces, int32_t count, int64_t offset);
int64_t sceKernelPwritev(int32_t d, const Iovec* pieces, int32_t count, int64_t offset);
int64_t sceKernelLseek(int32_t d, int64_t offset, int32_t whence);
int64_t sceKernelGetdents(int32_t d, void* to, uint64_t bytes);
int64_t sceKernelGetdirentries(int32_t d, void* to, uint64_t bytes, int64_t* base);
int32_t sceKernelFtruncate(int32_t d, int64_t size);
int32_t sceKernelFsync(int32_t d);
int32_t sceKernelSync();
int64_t read(int32_t d, void* to, uint64_t bytes);
int64_t write(int32_t d, const void* from, uint64_t bytes);
int64_t pread(int32_t d, void* to, uint64_t bytes, int64_t offset);
int64_t pwrite(int32_t d, const void* from, uint64_t bytes, int64_t offset);
int64_t readv(int32_t d, const Iovec* pieces, int32_t count);
int64_t writev(int32_t d, const Iovec* pieces, int32_t count);
int64_t preadv(int32_t d, const Iovec* pieces, int32_t count, int64_t offset);
int64_t pwritev(int32_t d, const Iovec* pieces, int32_t count, int64_t offset);
int64_t lseek(int32_t d, int64_t offset, int32_t whence);
int64_t getdents(int32_t d, void* to, uint64_t bytes);
int64_t getdirentries(int32_t d, void* to, uint64_t bytes, int64_t* base);
int32_t ftruncate(int32_t d, int64_t size);
int32_t fsync(int32_t d);
void sync();

// ---- names.cpp
int32_t sceKernelMkdir(const char* path, uint32_t mode);
int32_t sceKernelRmdir(const char* path);
int32_t sceKernelUnlink(const char* path);
int32_t sceKernelRename(const char* from, const char* to);
int32_t mkdir(const char* path, uint32_t mode);
int32_t rmdir(const char* path);
int32_t unlink(const char* path);
int32_t rename(const char* from, const char* to);
int32_t chdir(const char* path);

// ---- status.cpp
int32_t sceKernelStat(const char* path, Stat* out);
int32_t sceKernelFstat(int32_t d, Stat* out);
int32_t sceKernelCheckReachability(const char* path);
int32_t sceKernelTruncate(const char* path, int64_t size);
int32_t sceKernelChmod(const char* path, uint32_t mode);
int32_t sceKernelFchmod(int32_t d, uint32_t mode);
int32_t sceKernelUtimes(const char* path, const Timeval* times);
int32_t sceKernelFutimes(int32_t d, const Timeval* times);
int32_t stat(const char* path, Stat* out);
int32_t fstat(int32_t d, Stat* out);
int32_t access(const char* path, int32_t mode);
int32_t truncate(const char* path, int64_t size);
int32_t chmod(const char* path, uint32_t mode);
int32_t fchmod(int32_t d, uint32_t mode);
int32_t utimes(const char* path, const Timeval* times);
int32_t futimes(int32_t d, const Timeval* times);
int32_t statfs(const char* path, FileSystemStat* out);
int32_t fstatfs(int32_t d, FileSystemStat* out);
int64_t pathconf(const char* path, int32_t name);
int64_t fpathconf(int32_t d, int32_t name);

// ---- control.cpp
int32_t sceKernelFcntl(int32_t d, int32_t command, int64_t argument);
int32_t sceKernelDup(int32_t d);
int32_t sceKernelDup2(int32_t d, int32_t to);
int32_t fcntl(int32_t d, int32_t command, int64_t argument);
int32_t dup(int32_t d);
int32_t dup2(int32_t d, int32_t to);
int32_t isatty(int32_t d);
int32_t ioctl(int32_t d, uint64_t request, void* argument);
int32_t sceKernelSetFsstParam(int32_t priority, uint64_t affinity);

// ---- locks.cpp
int64_t lock_file(const FileRef& file, int32_t operation);
int32_t sceKernelFlock(int32_t d, int32_t operation);
int32_t flock(int32_t d, int32_t operation);

// ---- ready.cpp
int32_t poll(PollEntry* entries, uint32_t count, int32_t timeout_ms);
int32_t select(int32_t count, uint64_t* readable, uint64_t* writable, uint64_t* exceptional, const Timeval* timeout);
int32_t pselect(int32_t count, uint64_t* readable, uint64_t* writable, uint64_t* exceptional, const Timespec* timeout, const void* signals);

// ---- aio.cpp
int32_t sceKernelAioInitializeImpl(void* parameters, int32_t bytes);
int32_t sceKernelAioInitializeParam(void* parameters);
int32_t sceKernelAioSetParam(void* parameters, int32_t which, int32_t value);
int32_t sceKernelAioSubmitReadCommands(AioCommand* commands, int32_t count, int32_t priority, int32_t* id);
int32_t sceKernelAioSubmitReadCommandsMultiple(AioCommand* commands, int32_t count, int32_t priority, int32_t* ids);
int32_t sceKernelAioSubmitWriteCommands(AioCommand* commands, int32_t count, int32_t priority, int32_t* id);
int32_t sceKernelAioSubmitWriteCommandsMultiple(AioCommand* commands, int32_t count, int32_t priority, int32_t* ids);
int32_t sceKernelAioPollRequest(int32_t id, uint32_t* state);
int32_t sceKernelAioPollRequests(const int32_t* ids, int32_t count, uint32_t* states);
int32_t sceKernelAioWaitRequest(int32_t id, uint32_t* state, uint32_t* microseconds);
int32_t sceKernelAioWaitRequests(const int32_t* ids, int32_t count, uint32_t* states, uint32_t mode, uint32_t* microseconds);
int32_t sceKernelAioCancelRequest(int32_t id, uint32_t* state);
int32_t sceKernelAioCancelRequests(const int32_t* ids, int32_t count, uint32_t* states);
int32_t sceKernelAioDeleteRequest(int32_t id, int32_t* result);
int32_t sceKernelAioDeleteRequests(const int32_t* ids, int32_t count, int32_t* results);

}  // namespace nue::legacy::ps4::system::files
