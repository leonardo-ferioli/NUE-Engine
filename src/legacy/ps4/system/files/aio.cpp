// The console's asynchronous file functions (sceKernelAio...), over aio_queue.hpp.
#include "files/aio_queue.hpp"
#include "files/functions.hpp"
#include "threads/pthread.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::ps4::system::files {
namespace {

constexpr int32_t kMostAtOnce = 128;                                     // ids in one call

int32_t submit(const AioCommand* commands, int32_t count, int32_t priority, int32_t* ids, Way way, bool one_each) {
    checkpoint(self());
    if (!commands || !ids) return kernel_error(kEFAULT);
    if (count <= 0) return kernel_error(kEINVAL);
    for (int32_t i = 0; i < count; ++i) if (!commands[i].result) return kernel_error(kEFAULT);
    aio_queue().submit(commands, count, priority, way, ids, one_each);
    return 0;
}

int32_t wrong(const int32_t* ids, int32_t count, const void* answers) {
    checkpoint(self());
    if (!ids || !answers) return kernel_error(kEFAULT);
    return count <= 0 || count > kMostAtOnce ? kernel_error(kEINVAL) : 0;
}
int32_t known(bool all) { return all ? 0 : kernel_error(kEINVAL); }

// `microseconds`: how long at most, and afterwards what is left of it. Null: for ever.
int32_t wait(const int32_t* ids, int32_t count, uint32_t* states, AioWaitMode mode, uint32_t* microseconds) {
    const int64_t deadline = microseconds ? nue_time_ns() + int64_t(*microseconds) * 1000 : kForever;
    const int32_t error = aio_queue().wait(ids, count, states, mode, deadline);
    if (microseconds) *microseconds = error == kETIMEDOUT ? 0 : uint32_t(std::clamp<int64_t>((deadline - nue_time_ns()) / 1000, 0, *microseconds));
    return error ? kernel_error(error) : 0;
}

}  // namespace

// The parameters say how many commands the console's kernel works on at once, by priority. Here that is SystemConfig::io_threads.
int32_t sceKernelAioInitializeImpl(void*, int32_t) { return 0; }
int32_t sceKernelAioInitializeParam(void*) { return 0; }
int32_t sceKernelAioSetParam(void*, int32_t, int32_t) { return 0; }

int32_t sceKernelAioSubmitReadCommands(AioCommand* commands, int32_t count, int32_t priority, int32_t* id) {
    return submit(commands, count, priority, id, Way::Read, false);
}
int32_t sceKernelAioSubmitReadCommandsMultiple(AioCommand* commands, int32_t count, int32_t priority, int32_t* ids) {
    return submit(commands, count, priority, ids, Way::Read, true);
}
int32_t sceKernelAioSubmitWriteCommands(AioCommand* commands, int32_t count, int32_t priority, int32_t* id) {
    return submit(commands, count, priority, id, Way::Write, false);
}
int32_t sceKernelAioSubmitWriteCommandsMultiple(AioCommand* commands, int32_t count, int32_t priority, int32_t* ids) {
    return submit(commands, count, priority, ids, Way::Write, true);
}

int32_t sceKernelAioPollRequests(const int32_t* ids, int32_t count, uint32_t* states) {
    if (const int32_t error = wrong(ids, count, states)) return error;
    return known(aio_queue().states(ids, count, states));
}
int32_t sceKernelAioCancelRequests(const int32_t* ids, int32_t count, uint32_t* states) {
    if (const int32_t error = wrong(ids, count, states)) return error;
    return known(aio_queue().cancel(ids, count, states));
}
int32_t sceKernelAioDeleteRequests(const int32_t* ids, int32_t count, int32_t* results) {
    if (const int32_t error = wrong(ids, count, results)) return error;
    return known(aio_queue().forget(ids, count, results));
}
int32_t sceKernelAioWaitRequests(const int32_t* ids, int32_t count, uint32_t* states, uint32_t mode, uint32_t* microseconds) {
    if (const int32_t error = wrong(ids, count, states)) return error;
    if (mode != kAioWaitAll && mode != kAioWaitAny) return kernel_error(kEINVAL);
    return wait(ids, count, states, AioWaitMode(mode), microseconds);
}

int32_t sceKernelAioPollRequest(int32_t id, uint32_t* state) { return sceKernelAioPollRequests(&id, 1, state); }
int32_t sceKernelAioCancelRequest(int32_t id, uint32_t* state) { return sceKernelAioCancelRequests(&id, 1, state); }
int32_t sceKernelAioDeleteRequest(int32_t id, int32_t* result) { return sceKernelAioDeleteRequests(&id, 1, result); }
int32_t sceKernelAioWaitRequest(int32_t id, uint32_t* state, uint32_t* microseconds) {
    return sceKernelAioWaitRequests(&id, 1, state, kAioWaitAll, microseconds);
}

}  // namespace nue::legacy::ps4::system::files
