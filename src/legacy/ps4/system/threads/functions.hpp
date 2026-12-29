// The functions a title calls, under their POSIX names. They return 0 or the number of the error, and their scePthread... twins the same as a kernel error:
// exports.cpp makes those out of these (Sce). The few that differ in more than that are here with their names in small letters.
//
// Handles and the title's variables are plain numbers: uint64_t is a ScePthread, uint64_t* a variable of the title that holds the address of one of our
// objects.
#pragma once
#include "threads/attributes.hpp"
#include "threads/deadline.hpp"

#include "nue_legacy/ps4/bridge/abi.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::threads {

// ---- create.cpp
int32_t pthread_create(uint64_t* thread, const uint64_t* attr, uint64_t entry, uint64_t argument);
int32_t pthread_create_name_np(uint64_t* thread, const uint64_t* attr, uint64_t entry, uint64_t argument, const char* name);
// ---- finish.cpp
void pthread_exit(X64Context& c, uint64_t result);
void cleanup_push(uint64_t routine, uint64_t argument);                  // `pthread_cleanup_push` is a macro in some hosts' <pthread.h>
void cleanup_push_imp(uint64_t routine, uint64_t argument, void* info);
void cleanup_pop(X64Context& c, int32_t execute);
// ---- join.cpp
int32_t pthread_join(uint64_t thread, uint64_t* result);
int32_t pthread_timedjoin_np(uint64_t thread, uint64_t* result, const Timespec* until);
int32_t pthread_detach(uint64_t thread);
// ---- cancel.cpp
int32_t pthread_cancel(uint64_t thread);
int32_t pthread_setcancelstate(int32_t state, int32_t* old);
int32_t pthread_setcanceltype(int32_t type, int32_t* old);
void pthread_testcancel();
// ---- identity.cpp
uint64_t pthread_self();
int32_t pthread_equal(uint64_t a, uint64_t b);
int32_t pthread_getthreadid_np();
int32_t pthread_main_np();
int32_t pthread_getname_np(uint64_t thread, char* name);
int32_t pthread_rename_np(uint64_t thread, const char* name);
int32_t pthread_getcpuclockid(uint64_t thread, int32_t* clock);
// ---- scheduling.cpp
void pthread_yield();
int32_t sched_yield();
int32_t sched_get_priority_max(int32_t policy);
int32_t sched_get_priority_min(int32_t policy);
int32_t pthread_getprio(uint64_t thread, int32_t* priority);
int32_t pthread_setprio(uint64_t thread, int32_t priority);
int32_t pthread_getschedparam(uint64_t thread, int32_t* policy, int32_t* priority);
int32_t pthread_setschedparam(uint64_t thread, int32_t policy, const int32_t* priority);
int32_t pthread_getaffinity_np(uint64_t thread, uint64_t bytes, CpuSet* set);
int32_t pthread_setaffinity_np(uint64_t thread, uint64_t bytes, const CpuSet* set);
int32_t getaffinity(uint64_t thread, uint64_t* mask);
int32_t setaffinity(uint64_t thread, uint64_t mask);
int32_t pthread_getconcurrency();
int32_t pthread_setconcurrency(int32_t level);
int32_t set_besteffort(uint64_t thread, int32_t on);
void host_scheduling(Pthread& t);                                        // hands its priority and its cores to the host's thread; t.mutex is held
// ---- suspend.cpp
int32_t pthread_suspend_np(uint64_t thread);
int32_t pthread_resume_np(uint64_t thread);
void pthread_suspend_all_np();
void pthread_resume_all_np();
int32_t pthread_single_np();
int32_t pthread_multi_np();
// ---- attributes.cpp
int32_t pthread_attr_init(uint64_t* attr);
int32_t pthread_attr_destroy(uint64_t* attr);
int32_t pthread_attr_getstacksize(const uint64_t* attr, uint64_t* bytes);
int32_t pthread_attr_setstacksize(uint64_t* attr, uint64_t bytes);
int32_t pthread_attr_getstackaddr(const uint64_t* attr, uint64_t* address);
int32_t pthread_attr_setstackaddr(uint64_t* attr, uint64_t address);
int32_t pthread_attr_getstack(const uint64_t* attr, uint64_t* address, uint64_t* bytes);
int32_t pthread_attr_setstack(uint64_t* attr, uint64_t address, uint64_t bytes);
int32_t pthread_attr_getguardsize(const uint64_t* attr, uint64_t* bytes);
int32_t pthread_attr_setguardsize(uint64_t* attr, uint64_t bytes);
int32_t pthread_attr_getdetachstate(const uint64_t* attr, int32_t* state);
int32_t pthread_attr_setdetachstate(uint64_t* attr, int32_t state);
int32_t pthread_attr_getinheritsched(const uint64_t* attr, int32_t* inherit);
int32_t pthread_attr_setinheritsched(uint64_t* attr, int32_t inherit);
int32_t pthread_attr_getschedpolicy(const uint64_t* attr, int32_t* policy);
int32_t pthread_attr_setschedpolicy(uint64_t* attr, int32_t policy);
int32_t pthread_attr_getschedparam(const uint64_t* attr, int32_t* priority);
int32_t pthread_attr_setschedparam(uint64_t* attr, const int32_t* priority);
int32_t pthread_attr_getscope(const uint64_t* attr, int32_t* scope);
int32_t pthread_attr_setscope(uint64_t* attr, int32_t scope);
int32_t pthread_attr_getsolosched_np(const uint64_t* attr, int32_t* solo);
int32_t pthread_attr_setsolosched_np(uint64_t* attr, int32_t solo);
int32_t pthread_attr_setcreatesuspend_np(uint64_t* attr);
int32_t pthread_attr_getaffinity_np(const uint64_t* attr, uint64_t bytes, CpuSet* set);
int32_t pthread_attr_setaffinity_np(uint64_t* attr, uint64_t bytes, const CpuSet* set);
int32_t attr_getaffinity(const uint64_t* attr, uint64_t* mask);
int32_t attr_setaffinity(uint64_t* attr, uint64_t mask);
int32_t pthread_attr_get_np(uint64_t thread, uint64_t* attr);
int32_t pthread_set_defaultstacksize_np(uint64_t bytes);
// ---- keys.cpp
int32_t pthread_key_create(int32_t* key, uint64_t destructor);
int32_t pthread_key_delete(int32_t key);
int32_t pthread_setspecific(int32_t key, uint64_t value);
uint64_t pthread_getspecific(int32_t key);
// ---- once.cpp
struct GuestOnce { int32_t state; int32_t unused; uint64_t mutex; };
int32_t pthread_once(X64Context& c, GuestOnce* once, uint64_t routine);
int32_t pthread_atfork(uint64_t prepare, uint64_t parent, uint64_t child);
// ---- mutex.cpp
int32_t pthread_mutex_init(uint64_t* mutex, const uint64_t* attr);
int32_t mutex_init_named(uint64_t* mutex, const uint64_t* attr, const char* name);
int32_t pthread_mutex_destroy(uint64_t* mutex);
int32_t pthread_mutex_lock(uint64_t* mutex);
int32_t pthread_mutex_trylock(uint64_t* mutex);
int32_t pthread_mutex_timedlock(uint64_t* mutex, const Timespec* until);
int32_t pthread_mutex_reltimedlock_np(uint64_t* mutex, uint32_t microseconds);
int32_t pthread_mutex_unlock(uint64_t* mutex);
int32_t pthread_mutex_isowned_np(uint64_t* mutex);
int32_t pthread_mutex_getspinloops_np(uint64_t* mutex, int32_t* count);
int32_t pthread_mutex_setspinloops_np(uint64_t* mutex, int32_t count);
int32_t pthread_mutex_getyieldloops_np(uint64_t* mutex, int32_t* count);
int32_t pthread_mutex_setyieldloops_np(uint64_t* mutex, int32_t count);
int32_t pthread_mutex_getprioceiling(uint64_t* mutex, int32_t* ceiling);
int32_t pthread_mutex_setprioceiling(uint64_t* mutex, int32_t ceiling, int32_t* old);
int32_t pthread_mutex_setname_np(uint64_t* mutex, const char* name);
// ---- mutex_attributes.cpp
int32_t pthread_mutexattr_init(uint64_t* attr);
int32_t pthread_mutexattr_destroy(uint64_t* attr);
int32_t pthread_mutexattr_gettype(const uint64_t* attr, int32_t* type);
int32_t pthread_mutexattr_settype(uint64_t* attr, int32_t type);
int32_t pthread_mutexattr_getkind_np(uint64_t attr);
int32_t pthread_mutexattr_setkind_np(uint64_t* attr, int32_t kind);
int32_t pthread_mutexattr_getprotocol(const uint64_t* attr, int32_t* protocol);
int32_t pthread_mutexattr_setprotocol(uint64_t* attr, int32_t protocol);
int32_t pthread_mutexattr_getprioceiling(const uint64_t* attr, int32_t* ceiling);
int32_t pthread_mutexattr_setprioceiling(uint64_t* attr, int32_t ceiling);
int32_t pthread_mutexattr_getpshared(const uint64_t* attr, int32_t* shared);
int32_t pthread_mutexattr_setpshared(uint64_t* attr, int32_t shared);
int32_t pthread_mutexattr_getgen_np(const uint64_t* attr, int32_t* gen);
int32_t pthread_mutexattr_setgen_np(uint64_t* attr, int32_t gen);
// ---- condition.cpp
int32_t pthread_cond_init(uint64_t* cond, const uint64_t* attr);
int32_t cond_init_named(uint64_t* cond, const uint64_t* attr, const char* name);
int32_t pthread_cond_destroy(uint64_t* cond);
int32_t pthread_cond_wait(uint64_t* cond, uint64_t* mutex);
int32_t pthread_cond_timedwait(uint64_t* cond, uint64_t* mutex, const Timespec* until);
int32_t pthread_cond_reltimedwait_np(uint64_t* cond, uint64_t* mutex, uint32_t microseconds);
int32_t pthread_cond_signal(uint64_t* cond);
int32_t pthread_cond_signalto_np(uint64_t* cond, uint64_t thread);
int32_t pthread_cond_broadcast(uint64_t* cond);
int32_t pthread_cond_setname_np(uint64_t* cond, const char* name);
int32_t pthread_condattr_init(uint64_t* attr);
int32_t pthread_condattr_destroy(uint64_t* attr);
int32_t pthread_condattr_getclock(const uint64_t* attr, int32_t* clock);
int32_t pthread_condattr_setclock(uint64_t* attr, int32_t clock);
int32_t pthread_condattr_getpshared(const uint64_t* attr, int32_t* shared);
int32_t pthread_condattr_setpshared(uint64_t* attr, int32_t shared);
// ---- rwlock.cpp
int32_t pthread_rwlock_init(uint64_t* lock, const uint64_t* attr);
int32_t rwlock_init_named(uint64_t* lock, const uint64_t* attr, const char* name);
int32_t pthread_rwlock_destroy(uint64_t* lock);
int32_t pthread_rwlock_rdlock(uint64_t* lock);
int32_t pthread_rwlock_tryrdlock(uint64_t* lock);
int32_t pthread_rwlock_timedrdlock(uint64_t* lock, const Timespec* until);
int32_t pthread_rwlock_reltimedrdlock_np(uint64_t* lock, uint32_t microseconds);
int32_t pthread_rwlock_wrlock(uint64_t* lock);
int32_t pthread_rwlock_trywrlock(uint64_t* lock);
int32_t pthread_rwlock_timedwrlock(uint64_t* lock, const Timespec* until);
int32_t pthread_rwlock_reltimedwrlock_np(uint64_t* lock, uint32_t microseconds);
int32_t pthread_rwlock_unlock(uint64_t* lock);
int32_t pthread_rwlock_setname_np(uint64_t* lock, const char* name);
int32_t pthread_rwlockattr_init(uint64_t* attr);
int32_t pthread_rwlockattr_destroy(uint64_t* attr);
int32_t pthread_rwlockattr_gettype_np(const uint64_t* attr, int32_t* type);
int32_t pthread_rwlockattr_settype_np(uint64_t* attr, int32_t type);
int32_t pthread_rwlockattr_getpshared(const uint64_t* attr, int32_t* shared);
int32_t pthread_rwlockattr_setpshared(uint64_t* attr, int32_t shared);
// ---- barrier.cpp
int32_t pthread_barrier_init(uint64_t* barrier, const uint64_t* attr, uint32_t count);
int32_t barrier_init_named(uint64_t* barrier, const uint64_t* attr, uint32_t count, const char* name);
int32_t pthread_barrier_destroy(uint64_t* barrier);
int32_t pthread_barrier_wait(uint64_t* barrier);                         // -1 for one of them, 0 for the others
int32_t pthread_barrier_setname_np(uint64_t* barrier, const char* name);
int32_t pthread_barrierattr_init(uint64_t* attr);
int32_t pthread_barrierattr_destroy(uint64_t* attr);
int32_t pthread_barrierattr_getpshared(const uint64_t* attr, int32_t* shared);
int32_t pthread_barrierattr_setpshared(uint64_t* attr, int32_t shared);
// ---- spin.cpp
int32_t pthread_spin_init(uint64_t* lock, int32_t shared);
int32_t pthread_spin_destroy(uint64_t* lock);
int32_t pthread_spin_lock(uint64_t* lock);
int32_t pthread_spin_trylock(uint64_t* lock);
int32_t pthread_spin_unlock(uint64_t* lock);
// ---- thread_atexit.cpp: what the C library of the title registers with libkernel
void _sceKernelSetThreadDtors(uint64_t function);
void _sceKernelSetThreadAtexitCount(uint64_t function);
void _sceKernelSetThreadAtexitReport(uint64_t function);
int32_t _sceKernelRtldThreadAtexitIncrement(uint64_t address);
int32_t _sceKernelRtldThreadAtexitDecrement(uint64_t address);

}  // namespace nue::legacy::ps4::system::threads
