// pthread_spin_*: locks whose waiters do not sleep. They give their processor away now and then all the same: the console's seven cores are more than some
// hosts have.
#include "threads/spin.hpp"
#include "threads/functions.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4::system::threads {
namespace {

struct Spin {
    std::atomic<uint32_t> taken{0};
    void renew() { taken = 0; }
};
Spin* spin_of(uint64_t* variable) { return variable ? object_at<Spin>(shared(variable).load(std::memory_order_acquire)) : nullptr; }

}  // namespace

int32_t pthread_spin_init(uint64_t* variable, int32_t between_processes) {
    if (!variable || between_processes) return kEINVAL;
    shared(variable).store(reinterpret_cast<uint64_t>(stable<Spin>().take()), std::memory_order_release);
    return 0;
}
int32_t pthread_spin_destroy(uint64_t* variable) {
    Spin* const s = spin_of(variable);
    if (!s) return kEINVAL;
    shared(variable).store(0, std::memory_order_release);
    stable<Spin>().give(s);
    return 0;
}
int32_t pthread_spin_lock(uint64_t* variable) {
    Spin* const s = spin_of(variable);
    if (!s) return kEINVAL;
    while (s->taken.exchange(1, std::memory_order_acquire)) {
        for (int i = 0; i < 200 && s->taken.load(std::memory_order_relaxed); ++i) breathe();
        if (!s->taken.load(std::memory_order_relaxed)) continue;
        checkpoint(self());
        nue_thread_yield();
    }
    return 0;
}
int32_t pthread_spin_trylock(uint64_t* variable) {
    Spin* const s = spin_of(variable);
    if (!s) return kEINVAL;
    return s->taken.exchange(1, std::memory_order_acquire) ? kEBUSY : 0;
}
int32_t pthread_spin_unlock(uint64_t* variable) {
    Spin* const s = spin_of(variable);
    if (!s) return kEINVAL;
    s->taken.store(0, std::memory_order_release);
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
