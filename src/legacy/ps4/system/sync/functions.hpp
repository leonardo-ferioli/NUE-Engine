// The functions of libkernel that sync/ gives to titles. Those with POSIX names return -1 and set errno; the others return kernel errors.
#pragma once
#include "threads/deadline.hpp"

#include "nue_legacy/ps4/bridge/abi.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::sync {

// ---- semaphore.cpp. A handle is a small number in a variable of 64 bits
int32_t sceKernelCreateSema(uint64_t* sema, const char* name, uint32_t attributes, int32_t initial, int32_t most, const void* option);
int32_t sceKernelDeleteSema(uint64_t sema);
int32_t sceKernelWaitSema(uint64_t sema, int32_t need, uint32_t* timeout);
int32_t sceKernelPollSema(uint64_t sema, int32_t need);
int32_t sceKernelSignalSema(uint64_t sema, int32_t units);
int32_t sceKernelCancelSema(uint64_t sema, int32_t count, int32_t* waiting);
int32_t sceKernelOpenSema(uint64_t* sema, const char* name);
int32_t sceKernelCloseSema(uint64_t sema);

// ---- event_flag.cpp
int32_t sceKernelCreateEventFlag(uint64_t* flag, const char* name, uint32_t attributes, uint64_t bits, const void* option);
int32_t sceKernelDeleteEventFlag(uint64_t flag);
int32_t sceKernelWaitEventFlag(uint64_t flag, uint64_t pattern, uint32_t mode, uint64_t* result, uint32_t* timeout);
int32_t sceKernelPollEventFlag(uint64_t flag, uint64_t pattern, uint32_t mode, uint64_t* result);
int32_t sceKernelSetEventFlag(uint64_t flag, uint64_t bits);
int32_t sceKernelClearEventFlag(uint64_t flag, uint64_t keep);
int32_t sceKernelCancelEventFlag(uint64_t flag, uint64_t bits, int32_t* waiting);
int32_t sceKernelOpenEventFlag(uint64_t* flag, const char* name);
int32_t sceKernelCloseEventFlag(uint64_t flag);

// ---- posix_semaphore.cpp, named_semaphore.cpp
int32_t sem_init(uint64_t* sem, int32_t shared, uint32_t units);
int32_t sem_destroy(uint64_t* sem);
int32_t sem_wait(uint64_t* sem);
int32_t sem_trywait(uint64_t* sem);
int32_t sem_timedwait(uint64_t* sem, const Timespec* until);
int32_t sem_reltimedwait_np(uint64_t* sem, uint32_t microseconds);
int32_t sem_post(uint64_t* sem);
int32_t sem_getvalue(uint64_t* sem, int32_t* units);
int32_t sem_setname(uint64_t* sem, const char* name);
uint64_t* sem_open(const char* name, int32_t flags, VarArgs more);
int32_t sem_close(uint64_t* sem);
int32_t sem_unlink(const char* name);
int32_t scePthreadSemInit(uint64_t* sem, int32_t flag, uint32_t units, const char* name);
int32_t scePthreadSemDestroy(uint64_t* sem);
int32_t scePthreadSemWait(uint64_t* sem);
int32_t scePthreadSemTrywait(uint64_t* sem);
int32_t scePthreadSemTimedwait(uint64_t* sem, uint32_t microseconds);
int32_t scePthreadSemPost(uint64_t* sem);
int32_t scePthreadSemGetvalue(uint64_t* sem, int32_t* units);

// ---- equeue_functions.cpp
int32_t sceKernelCreateEqueue(uint64_t* queue, const char* name);
int32_t sceKernelDeleteEqueue(uint64_t queue);
int32_t sceKernelGetKqueueFromEqueue(uint64_t queue);
int32_t sceKernelWaitEqueue(uint64_t queue, KernelEvent* events, int32_t room, int32_t* count, const uint32_t* timeout);
int32_t sceKernelAddUserEvent(uint64_t queue, int32_t id);
int32_t sceKernelAddUserEventEdge(uint64_t queue, int32_t id);
int32_t sceKernelTriggerUserEvent(uint64_t queue, int32_t id, uint64_t user);
int32_t sceKernelDeleteUserEvent(uint64_t queue, int32_t id);
int32_t sceKernelAddTimerEvent(uint64_t queue, int32_t id, uint32_t microseconds, uint64_t user);
int32_t sceKernelDeleteTimerEvent(uint64_t queue, int32_t id);
int32_t sceKernelAddHRTimerEvent(uint64_t queue, int32_t id, const Timespec* from_now, uint64_t user);
int32_t sceKernelDeleteHRTimerEvent(uint64_t queue, int32_t id);
int32_t sceKernelAddReadEvent(uint64_t queue, int32_t fd, uint64_t bytes, uint64_t user);
int32_t sceKernelDeleteReadEvent(uint64_t queue, int32_t fd);
int32_t sceKernelAddWriteEvent(uint64_t queue, int32_t fd, uint64_t bytes, uint64_t user);
int32_t sceKernelDeleteWriteEvent(uint64_t queue, int32_t fd);
int32_t sceKernelAddFileEvent(uint64_t queue, int32_t fd, uint32_t notes, uint64_t user);
int32_t sceKernelDeleteFileEvent(uint64_t queue, int32_t fd);
uint64_t sceKernelGetEventId(const KernelEvent* event);
int32_t sceKernelGetEventFilter(const KernelEvent* event);
uint32_t sceKernelGetEventFflags(const KernelEvent* event);
int64_t sceKernelGetEventData(const KernelEvent* event);
uint64_t sceKernelGetEventUserData(const KernelEvent* event);
int32_t sceKernelGetEventError(const KernelEvent* event);

// ---- kevent.cpp, umtx.cpp
int32_t kqueue();
int32_t kevent(int32_t queue, const KernelEvent* changes, int32_t change_count, KernelEvent* events, int32_t room, const Timespec* timeout);
int32_t _umtx_op(void* object, int32_t operation, uint64_t value, void* first, void* second);

}  // namespace nue::legacy::ps4::system::sync
