// pthread_mutexattr_*.
#include "threads/functions.hpp"
#include "threads/mutex.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

namespace nue::legacy::ps4::system::threads {

MutexAttributes* mutex_attributes_of(const uint64_t* variable) { return variable ? object_at<MutexAttributes>(*variable) : nullptr; }

int32_t pthread_mutexattr_init(uint64_t* attr) {
    if (!attr) return kEINVAL;
    *attr = reinterpret_cast<uint64_t>(stable<MutexAttributes>().take());
    return 0;
}
int32_t pthread_mutexattr_destroy(uint64_t* attr) {
    MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a) return kEINVAL;
    *attr = 0;
    stable<MutexAttributes>().give(a);
    return 0;
}
int32_t pthread_mutexattr_gettype(const uint64_t* attr, int32_t* type) {
    const MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || !type) return kEINVAL;
    *type = a->type;
    return 0;
}
int32_t pthread_mutexattr_settype(uint64_t* attr, int32_t type) {
    MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || type < kErrorCheck || type > kAdaptive) return kEINVAL;
    a->type = type;
    return 0;
}
// The older two of FreeBSD take the attributes themselves, and say what is wrong through errno.
int32_t pthread_mutexattr_getkind_np(uint64_t attr) {
    const MutexAttributes* const a = mutex_attributes_of(&attr);
    return a ? a->type : posix_error(kEINVAL);
}
int32_t pthread_mutexattr_setkind_np(uint64_t* attr, int32_t kind) { return pthread_mutexattr_settype(attr, kind) ? posix_error(kEINVAL) : 0; }

int32_t pthread_mutexattr_getprotocol(const uint64_t* attr, int32_t* protocol) {
    const MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || !protocol) return kEINVAL;
    *protocol = a->protocol;
    return 0;
}
int32_t pthread_mutexattr_setprotocol(uint64_t* attr, int32_t protocol) {
    MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || protocol < kProtocolNone || protocol > kProtocolProtect) return kEINVAL;
    a->protocol = protocol;
    a->ceiling = kPriorityLowest;
    return 0;
}
int32_t pthread_mutexattr_getprioceiling(const uint64_t* attr, int32_t* ceiling) {
    const MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || !ceiling || a->protocol != kProtocolProtect) return kEINVAL;
    *ceiling = a->ceiling;
    return 0;
}
int32_t pthread_mutexattr_setprioceiling(uint64_t* attr, int32_t ceiling) {
    MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || a->protocol != kProtocolProtect || ceiling < kPriorityHighest || ceiling > kPriorityLowest) return kEINVAL;
    a->ceiling = ceiling;
    return 0;
}
// Between processes: there is one.
int32_t pthread_mutexattr_getpshared(const uint64_t* attr, int32_t* shared) {
    if (!mutex_attributes_of(attr) || !shared) return kEINVAL;
    *shared = 0;
    return 0;
}
int32_t pthread_mutexattr_setpshared(uint64_t* attr, int32_t shared) { return mutex_attributes_of(attr) && shared == 0 ? 0 : kEINVAL; }
int32_t pthread_mutexattr_getgen_np(const uint64_t* attr, int32_t* gen) {
    const MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a || !gen) return kEINVAL;
    *gen = a->gen;
    return 0;
}
int32_t pthread_mutexattr_setgen_np(uint64_t* attr, int32_t gen) {
    MutexAttributes* const a = mutex_attributes_of(attr);
    if (!a) return kEINVAL;
    a->gen = gen;
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
