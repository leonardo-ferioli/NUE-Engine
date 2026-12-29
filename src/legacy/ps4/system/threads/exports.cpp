// system/threads: pthreads. Package ps4-kernel-threads. The functions are in functions.hpp and the files it names; here are the tables that images are linked
// against. Every function is in libkernel and libScePosix under its POSIX name, where it returns the number of the error, and in libkernel as scePthread...,
// where the same is a kernel error.
#include "threads/functions.hpp"
#include "module.hpp"

#include <iterator>

namespace nue::legacy::ps4::system {
namespace threads {
namespace {

template <auto F> struct Sce;
template <class... A, int32_t (*F)(A...)> struct Sce<F> {
    static int32_t call(A... arguments) {
        const int32_t error = F(arguments...);
        return error > 0 ? kernel_error(error) : error;     // -1 (the last one at a barrier) is not an error
    }
};
#define SCE(name, function) NUE_PS4_EXPORT_AS("scePthread" name, Sce<&function>::call, Done, "")
#define SCE_NOTE(name, function, status, note) NUE_PS4_EXPORT_AS("scePthread" name, Sce<&function>::call, status, note)
#define SAME(name, function) NUE_PS4_EXPORT_AS("scePthread" name, function, Done, "")
#define NAMED(name, function) NUE_PS4_EXPORT_AS(name, function, Done, "")

const char kSuspend[] = "a thread stops at its next call of the system, or where it waits already";
const char kProtocol[] = "kept and told back; no thread is lifted to it";
const char kOneEach[] = "every thread has a thread of the host's to itself";
const char kSolo[] = "kept and told back";

const Export kPosix[] = {
    // threads
    NAMED("pthread_create", pthread_create), NAMED("pthread_create_name_np", pthread_create_name_np), NAMED("pthread_join", pthread_join),
    NAMED("pthread_timedjoin_np", pthread_timedjoin_np), NAMED("pthread_detach", pthread_detach), NAMED("pthread_exit", pthread_exit),
    NAMED("pthread_self", pthread_self), NAMED("pthread_equal", pthread_equal), NAMED("pthread_yield", pthread_yield), NAMED("sched_yield", sched_yield),
    NAMED("pthread_getthreadid_np", pthread_getthreadid_np), NAMED("pthread_main_np", pthread_main_np), NAMED("pthread_getname_np", pthread_getname_np),
    NAMED("pthread_get_name_np", pthread_getname_np), NAMED("pthread_rename_np", pthread_rename_np), NAMED("pthread_set_name_np", pthread_rename_np),
    NAMED("pthread_setname_np", pthread_rename_np), NAMED("pthread_getcpuclockid", pthread_getcpuclockid), NAMED("pthread_cancel", pthread_cancel),
    NAMED("pthread_setcancelstate", pthread_setcancelstate),
    NUE_PS4_EXPORT_AS("pthread_setcanceltype", pthread_setcanceltype, Done, "asynchronous: at the next call of the system"),
    NAMED("pthread_testcancel", pthread_testcancel), NAMED("pthread_cleanup_push", cleanup_push), NAMED("pthread_cleanup_pop", cleanup_pop),
    NAMED("__pthread_cleanup_push_imp", cleanup_push_imp), NAMED("__pthread_cleanup_pop_imp", cleanup_pop), NAMED("pthread_once", pthread_once),
    NUE_PS4_EXPORT_AS("pthread_atfork", pthread_atfork, Accepted, "nothing forks"),
    // priorities and cores
    NAMED("sched_get_priority_max", sched_get_priority_max), NAMED("sched_get_priority_min", sched_get_priority_min), NAMED("pthread_getprio", pthread_getprio),
    NAMED("pthread_setprio", pthread_setprio), NAMED("pthread_getschedparam", pthread_getschedparam), NAMED("pthread_setschedparam", pthread_setschedparam),
    NAMED("pthread_getaffinity_np", pthread_getaffinity_np), NAMED("pthread_setaffinity_np", pthread_setaffinity_np),
    NUE_PS4_EXPORT_AS("pthread_getconcurrency", pthread_getconcurrency, Accepted, kOneEach),
    NUE_PS4_EXPORT_AS("pthread_setconcurrency", pthread_setconcurrency, Accepted, kOneEach),
    // stopping others
    NUE_PS4_EXPORT_AS("pthread_suspend_np", pthread_suspend_np, Done, kSuspend), NAMED("pthread_resume_np", pthread_resume_np),
    NUE_PS4_EXPORT_AS("pthread_suspend_all_np", pthread_suspend_all_np, Done, kSuspend), NAMED("pthread_resume_all_np", pthread_resume_all_np),
    NUE_PS4_EXPORT_AS("pthread_single_np", pthread_single_np, Done, kSuspend), NAMED("pthread_multi_np", pthread_multi_np),
    // attributes
    NAMED("pthread_attr_init", pthread_attr_init), NAMED("pthread_attr_destroy", pthread_attr_destroy), NAMED("pthread_attr_get_np", pthread_attr_get_np),
    NAMED("pthread_attr_getstacksize", pthread_attr_getstacksize), NAMED("pthread_attr_setstacksize", pthread_attr_setstacksize),
    NAMED("pthread_attr_getstackaddr", pthread_attr_getstackaddr), NAMED("pthread_attr_setstackaddr", pthread_attr_setstackaddr),
    NAMED("pthread_attr_getstack", pthread_attr_getstack), NAMED("pthread_attr_setstack", pthread_attr_setstack),
    NAMED("pthread_attr_getguardsize", pthread_attr_getguardsize), NAMED("pthread_attr_setguardsize", pthread_attr_setguardsize),
    NAMED("pthread_attr_getdetachstate", pthread_attr_getdetachstate), NAMED("pthread_attr_setdetachstate", pthread_attr_setdetachstate),
    NAMED("pthread_attr_getinheritsched", pthread_attr_getinheritsched), NAMED("pthread_attr_setinheritsched", pthread_attr_setinheritsched),
    NAMED("pthread_attr_getschedpolicy", pthread_attr_getschedpolicy), NAMED("pthread_attr_setschedpolicy", pthread_attr_setschedpolicy),
    NAMED("pthread_attr_getschedparam", pthread_attr_getschedparam), NAMED("pthread_attr_setschedparam", pthread_attr_setschedparam),
    NAMED("pthread_attr_getscope", pthread_attr_getscope), NAMED("pthread_attr_setscope", pthread_attr_setscope),
    NAMED("pthread_attr_getaffinity_np", pthread_attr_getaffinity_np), NAMED("pthread_attr_setaffinity_np", pthread_attr_setaffinity_np),
    NAMED("pthread_attr_setcreatesuspend_np", pthread_attr_setcreatesuspend_np),
    NUE_PS4_EXPORT_AS("pthread_attr_getsolosched_np", pthread_attr_getsolosched_np, Accepted, kSolo),
    NUE_PS4_EXPORT_AS("pthread_attr_setsolosched_np", pthread_attr_setsolosched_np, Accepted, kSolo),
    NAMED("pthread_set_defaultstacksize_np", pthread_set_defaultstacksize_np),
    // keys
    NAMED("pthread_key_create", pthread_key_create), NAMED("pthread_key_delete", pthread_key_delete), NAMED("pthread_getspecific", pthread_getspecific),
    NAMED("pthread_setspecific", pthread_setspecific),
    // mutexes
    NAMED("pthread_mutex_init", pthread_mutex_init), NAMED("pthread_mutex_init_for_mono", pthread_mutex_init),
    NAMED("pthread_mutex_destroy", pthread_mutex_destroy), NAMED("pthread_mutex_lock", pthread_mutex_lock),
    NAMED("pthread_mutex_trylock", pthread_mutex_trylock), NAMED("pthread_mutex_timedlock", pthread_mutex_timedlock),
    NAMED("pthread_mutex_reltimedlock_np", pthread_mutex_reltimedlock_np), NAMED("pthread_mutex_unlock", pthread_mutex_unlock),
    NAMED("pthread_mutex_isowned_np", pthread_mutex_isowned_np), NAMED("pthread_mutex_getspinloops_np", pthread_mutex_getspinloops_np),
    NAMED("pthread_mutex_setspinloops_np", pthread_mutex_setspinloops_np), NAMED("pthread_mutex_getyieldloops_np", pthread_mutex_getyieldloops_np),
    NAMED("pthread_mutex_setyieldloops_np", pthread_mutex_setyieldloops_np),
    NUE_PS4_EXPORT_AS("pthread_mutex_getprioceiling", pthread_mutex_getprioceiling, Accepted, kProtocol),
    NUE_PS4_EXPORT_AS("pthread_mutex_setprioceiling", pthread_mutex_setprioceiling, Accepted, kProtocol),
    NAMED("pthread_mutex_setname_np", pthread_mutex_setname_np), NAMED("pthread_mutexattr_init", pthread_mutexattr_init),
    NAMED("pthread_mutexattr_destroy", pthread_mutexattr_destroy), NAMED("pthread_mutexattr_gettype", pthread_mutexattr_gettype),
    NAMED("pthread_mutexattr_settype", pthread_mutexattr_settype), NAMED("pthread_mutexattr_getkind_np", pthread_mutexattr_getkind_np),
    NAMED("pthread_mutexattr_setkind_np", pthread_mutexattr_setkind_np), NAMED("pthread_mutexattr_getprotocol", pthread_mutexattr_getprotocol),
    NUE_PS4_EXPORT_AS("pthread_mutexattr_setprotocol", pthread_mutexattr_setprotocol, Accepted, kProtocol),
    NAMED("pthread_mutexattr_getprioceiling", pthread_mutexattr_getprioceiling),
    NUE_PS4_EXPORT_AS("pthread_mutexattr_setprioceiling", pthread_mutexattr_setprioceiling, Accepted, kProtocol),
    NAMED("pthread_mutexattr_getpshared", pthread_mutexattr_getpshared), NAMED("pthread_mutexattr_setpshared", pthread_mutexattr_setpshared),
    NAMED("pthread_mutexattr_getgen_np", pthread_mutexattr_getgen_np), NAMED("pthread_mutexattr_setgen_np", pthread_mutexattr_setgen_np),
    // condition variables
    NAMED("pthread_cond_init", pthread_cond_init), NAMED("pthread_cond_destroy", pthread_cond_destroy), NAMED("pthread_cond_wait", pthread_cond_wait),
    NAMED("pthread_cond_timedwait", pthread_cond_timedwait), NAMED("pthread_cond_reltimedwait_np", pthread_cond_reltimedwait_np),
    NAMED("pthread_cond_signal", pthread_cond_signal), NAMED("pthread_cond_signalto_np", pthread_cond_signalto_np),
    NAMED("pthread_cond_broadcast", pthread_cond_broadcast), NAMED("pthread_cond_setname_np", pthread_cond_setname_np),
    NAMED("pthread_condattr_init", pthread_condattr_init), NAMED("pthread_condattr_destroy", pthread_condattr_destroy),
    NAMED("pthread_condattr_getclock", pthread_condattr_getclock), NAMED("pthread_condattr_setclock", pthread_condattr_setclock),
    NAMED("pthread_condattr_getpshared", pthread_condattr_getpshared), NAMED("pthread_condattr_setpshared", pthread_condattr_setpshared),
    // reader-writer locks
    NAMED("pthread_rwlock_init", pthread_rwlock_init), NAMED("pthread_rwlock_destroy", pthread_rwlock_destroy),
    NAMED("pthread_rwlock_rdlock", pthread_rwlock_rdlock), NAMED("pthread_rwlock_tryrdlock", pthread_rwlock_tryrdlock),
    NAMED("pthread_rwlock_timedrdlock", pthread_rwlock_timedrdlock), NAMED("pthread_rwlock_reltimedrdlock_np", pthread_rwlock_reltimedrdlock_np),
    NAMED("pthread_rwlock_wrlock", pthread_rwlock_wrlock), NAMED("pthread_rwlock_trywrlock", pthread_rwlock_trywrlock),
    NAMED("pthread_rwlock_timedwrlock", pthread_rwlock_timedwrlock), NAMED("pthread_rwlock_reltimedwrlock_np", pthread_rwlock_reltimedwrlock_np),
    NAMED("pthread_rwlock_unlock", pthread_rwlock_unlock), NAMED("pthread_rwlock_setname_np", pthread_rwlock_setname_np),
    NAMED("pthread_rwlockattr_init", pthread_rwlockattr_init), NAMED("pthread_rwlockattr_destroy", pthread_rwlockattr_destroy),
    NAMED("pthread_rwlockattr_gettype_np", pthread_rwlockattr_gettype_np),
    NUE_PS4_EXPORT_AS("pthread_rwlockattr_settype_np", pthread_rwlockattr_settype_np, Accepted, "kept and told back"),
    NAMED("pthread_rwlockattr_getpshared", pthread_rwlockattr_getpshared), NAMED("pthread_rwlockattr_setpshared", pthread_rwlockattr_setpshared),
    // barriers
    NAMED("pthread_barrier_init", pthread_barrier_init), NAMED("pthread_barrier_destroy", pthread_barrier_destroy),
    NAMED("pthread_barrier_wait", pthread_barrier_wait), NAMED("pthread_barrier_setname_np", pthread_barrier_setname_np),
    NAMED("pthread_barrierattr_init", pthread_barrierattr_init), NAMED("pthread_barrierattr_destroy", pthread_barrierattr_destroy),
    NAMED("pthread_barrierattr_getpshared", pthread_barrierattr_getpshared), NAMED("pthread_barrierattr_setpshared", pthread_barrierattr_setpshared),
    // spin locks
    NAMED("pthread_spin_init", pthread_spin_init), NAMED("pthread_spin_destroy", pthread_spin_destroy), NAMED("pthread_spin_lock", pthread_spin_lock),
    NAMED("pthread_spin_trylock", pthread_spin_trylock), NAMED("pthread_spin_unlock", pthread_spin_unlock),
    // the registers of a stopped thread, and what only the system and its tools call: named, so that a title that asks for one says which
    NUE_PS4_MISSING("pthread_get_user_context_np"), NUE_PS4_MISSING("pthread_set_user_context_np"), NUE_PS4_MISSING("pthread_suspend_user_context_np"),
    NUE_PS4_MISSING("pthread_resume_user_context_np"), NUE_PS4_MISSING("pthread_get_specificarray_np"), NUE_PS4_MISSING("pthread_getstack_np"),
    NUE_PS4_MISSING("pthread_setschedparam_np"), NUE_PS4_MISSING("pthread_switch_add_np"), NUE_PS4_MISSING("pthread_switch_delete_np"),
    NUE_PS4_MISSING("sched_getparam"), NUE_PS4_MISSING("sched_setparam"), NUE_PS4_MISSING("sched_getscheduler"), NUE_PS4_MISSING("sched_setscheduler"),
    NUE_PS4_MISSING("sched_rr_get_interval"),
};

const Export kKernel[] = {
    // threads
    SCE("Create", pthread_create_name_np), SCE("Join", pthread_join), SCE("Timedjoin", pthread_timedjoin_np), SCE("Detach", pthread_detach),
    SAME("Exit", pthread_exit), SAME("Self", pthread_self), SAME("Equal", pthread_equal), SAME("Yield", pthread_yield),
    SAME("Getthreadid", pthread_getthreadid_np), SAME("Main", pthread_main_np), SCE("Getname", pthread_getname_np), SCE("Rename", pthread_rename_np),
    SCE("SetName", pthread_rename_np), SCE("Getcpuclockid", pthread_getcpuclockid), SCE("Cancel", pthread_cancel),
    SCE("Setcancelstate", pthread_setcancelstate), SCE_NOTE("Setcanceltype", pthread_setcanceltype, Done, "asynchronous: at the next call of the system"),
    SAME("Testcancel", pthread_testcancel), SCE("Once", pthread_once), SCE_NOTE("Atfork", pthread_atfork, Accepted, "nothing forks"),
    // priorities and cores
    SCE("Getprio", pthread_getprio), SCE("Setprio", pthread_setprio), SCE("Getschedparam", pthread_getschedparam), SCE("Setschedparam", pthread_setschedparam),
    SCE("Getaffinity", getaffinity), SCE("Setaffinity", setaffinity), NUE_PS4_EXPORT_AS("scePthreadGetconcurrency", pthread_getconcurrency, Accepted, kOneEach),
    SCE_NOTE("Setconcurrency", pthread_setconcurrency, Accepted, kOneEach),
    SCE_NOTE("SetBesteffort", set_besteffort, Accepted, "the host's scheduler has no such class"),
    // stopping others
    SCE_NOTE("Suspend", pthread_suspend_np, Done, kSuspend), SCE("Resume", pthread_resume_np),
    NUE_PS4_EXPORT_AS("scePthreadSuspendAll", pthread_suspend_all_np, Done, kSuspend), SAME("ResumeAll", pthread_resume_all_np),
    SCE_NOTE("Single", pthread_single_np, Done, kSuspend), SCE("Multi", pthread_multi_np),
    // attributes
    SCE("AttrInit", pthread_attr_init), SCE("AttrDestroy", pthread_attr_destroy), SCE("AttrGet", pthread_attr_get_np),
    SCE("AttrGetstacksize", pthread_attr_getstacksize), SCE("AttrSetstacksize", pthread_attr_setstacksize), SCE("AttrGetstackaddr", pthread_attr_getstackaddr),
    SCE("AttrSetstackaddr", pthread_attr_setstackaddr), SCE("AttrGetstack", pthread_attr_getstack), SCE("AttrSetstack", pthread_attr_setstack),
    SCE("AttrGetguardsize", pthread_attr_getguardsize), SCE("AttrSetguardsize", pthread_attr_setguardsize),
    SCE("AttrGetdetachstate", pthread_attr_getdetachstate), SCE("AttrSetdetachstate", pthread_attr_setdetachstate),
    SCE("AttrGetinheritsched", pthread_attr_getinheritsched), SCE("AttrSetinheritsched", pthread_attr_setinheritsched),
    SCE("AttrGetschedpolicy", pthread_attr_getschedpolicy), SCE("AttrSetschedpolicy", pthread_attr_setschedpolicy),
    SCE("AttrGetschedparam", pthread_attr_getschedparam), SCE("AttrSetschedparam", pthread_attr_setschedparam), SCE("AttrGetscope", pthread_attr_getscope),
    SCE("AttrSetscope", pthread_attr_setscope), SCE("AttrGetaffinity", attr_getaffinity), SCE("AttrSetaffinity", attr_setaffinity),
    SCE("AttrSetcreatesuspend", pthread_attr_setcreatesuspend_np), SCE_NOTE("AttrGetsolosched", pthread_attr_getsolosched_np, Accepted, kSolo),
    SCE_NOTE("AttrSetsolosched", pthread_attr_setsolosched_np, Accepted, kSolo), SCE("SetDefaultstacksize", pthread_set_defaultstacksize_np),
    // keys
    SCE("KeyCreate", pthread_key_create), SCE("KeyDelete", pthread_key_delete), SAME("Getspecific", pthread_getspecific),
    SCE("Setspecific", pthread_setspecific),
    // mutexes
    SCE("MutexInit", mutex_init_named), SCE("MutexInitForInternalLibc", mutex_init_named), SCE("MutexDestroy", pthread_mutex_destroy),
    SCE("MutexLock", pthread_mutex_lock), SCE("MutexTrylock", pthread_mutex_trylock), SCE("MutexTimedlock", pthread_mutex_reltimedlock_np),
    SCE("MutexUnlock", pthread_mutex_unlock), SAME("MutexIsowned", pthread_mutex_isowned_np), SCE("MutexGetspinloops", pthread_mutex_getspinloops_np),
    SCE("MutexSetspinloops", pthread_mutex_setspinloops_np), SCE("MutexGetyieldloops", pthread_mutex_getyieldloops_np),
    SCE("MutexSetyieldloops", pthread_mutex_setyieldloops_np), SCE_NOTE("MutexGetprioceiling", pthread_mutex_getprioceiling, Accepted, kProtocol),
    SCE_NOTE("MutexSetprioceiling", pthread_mutex_setprioceiling, Accepted, kProtocol), SCE("MutexattrInit", pthread_mutexattr_init),
    SCE("MutexattrInitForInternalLibc", pthread_mutexattr_init), SCE("MutexattrDestroy", pthread_mutexattr_destroy),
    SCE("MutexattrGettype", pthread_mutexattr_gettype), SCE("MutexattrSettype", pthread_mutexattr_settype),
    SAME("MutexattrGetkind", pthread_mutexattr_getkind_np), SAME("MutexattrSetkind", pthread_mutexattr_setkind_np),
    SCE("MutexattrGetprotocol", pthread_mutexattr_getprotocol), SCE_NOTE("MutexattrSetprotocol", pthread_mutexattr_setprotocol, Accepted, kProtocol),
    SCE("MutexattrGetprioceiling", pthread_mutexattr_getprioceiling),
    SCE_NOTE("MutexattrSetprioceiling", pthread_mutexattr_setprioceiling, Accepted, kProtocol), SCE("MutexattrGetpshared", pthread_mutexattr_getpshared),
    SCE("MutexattrSetpshared", pthread_mutexattr_setpshared), SCE("MutexattrGetgen", pthread_mutexattr_getgen_np),
    SCE("MutexattrSetgen", pthread_mutexattr_setgen_np),
    // condition variables
    SCE("CondInit", cond_init_named), SCE("CondDestroy", pthread_cond_destroy), SCE("CondWait", pthread_cond_wait),
    SCE("CondTimedwait", pthread_cond_reltimedwait_np), SCE("CondSignal", pthread_cond_signal), SCE("CondSignalto", pthread_cond_signalto_np),
    SCE("CondBroadcast", pthread_cond_broadcast), SCE("CondattrInit", pthread_condattr_init), SCE("CondattrDestroy", pthread_condattr_destroy),
    SCE("CondattrGetclock", pthread_condattr_getclock), SCE("CondattrSetclock", pthread_condattr_setclock),
    SCE("CondattrGetpshared", pthread_condattr_getpshared), SCE("CondattrSetpshared", pthread_condattr_setpshared),
    // reader-writer locks
    SCE("RwlockInit", rwlock_init_named), SCE("RwlockDestroy", pthread_rwlock_destroy), SCE("RwlockRdlock", pthread_rwlock_rdlock),
    SCE("RwlockTryrdlock", pthread_rwlock_tryrdlock), SCE("RwlockTimedrdlock", pthread_rwlock_reltimedrdlock_np), SCE("RwlockWrlock", pthread_rwlock_wrlock),
    SCE("RwlockTrywrlock", pthread_rwlock_trywrlock), SCE("RwlockTimedwrlock", pthread_rwlock_reltimedwrlock_np), SCE("RwlockUnlock", pthread_rwlock_unlock),
    SCE("RwlockattrInit", pthread_rwlockattr_init), SCE("RwlockattrDestroy", pthread_rwlockattr_destroy),
    SCE("RwlockattrGettype", pthread_rwlockattr_gettype_np), SCE_NOTE("RwlockattrSettype", pthread_rwlockattr_settype_np, Accepted, "kept and told back"),
    SCE("RwlockattrGetpshared", pthread_rwlockattr_getpshared), SCE("RwlockattrSetpshared", pthread_rwlockattr_setpshared),
    // barriers
    SCE("BarrierInit", barrier_init_named), SCE("BarrierDestroy", pthread_barrier_destroy), SCE("BarrierWait", pthread_barrier_wait),
    SCE("BarrierattrInit", pthread_barrierattr_init), SCE("BarrierattrDestroy", pthread_barrierattr_destroy),
    SCE("BarrierattrGetpshared", pthread_barrierattr_getpshared), SCE("BarrierattrSetpshared", pthread_barrierattr_setpshared),
    // the C library's
    NUE_PS4_EXPORT(_sceKernelSetThreadDtors), NUE_PS4_EXPORT(_sceKernelSetThreadAtexitCount), NUE_PS4_EXPORT(_sceKernelSetThreadAtexitReport),
    NUE_PS4_EXPORT(_sceKernelRtldThreadAtexitIncrement), NUE_PS4_EXPORT(_sceKernelRtldThreadAtexitDecrement),
    NUE_PS4_MISSING("scePthreadRegisterThreadDeathHook"), NUE_PS4_MISSING("sceKernelGetThreadName"),
};

template <size_t N> void add(const char* library, const Export (&table)[N]) { add_library(library, "libkernel", table, N); }

}  // namespace
}  // namespace threads

void add_threads(Services&) {
    using namespace threads;
    for (const char* library : {"libkernel", "libkernel_unity"}) { add(library, kPosix); add(library, kKernel); }
    for (const char* library : {"libScePosix", "libkernel_psmkit"}) add(library, kPosix);
}

}  // namespace nue::legacy::ps4::system
