// What a thread has blocked, the stack of its handlers, and sets of signals.
#include "exceptions/functions.hpp"
#include "exceptions/state.hpp"

namespace nue::legacy::ps4::system::exceptions {
namespace {

enum How : int32_t { kBlock = 1, kUnblock = 2, kSet = 3 };
constexpr uint64_t kSmallestStack = 2048;

int32_t change(int32_t how, const SignalSet* fresh, SignalSet* old) {       // 0 or an errno
    Pthread& t = self();
    {
        const SignalSet wanted = fresh ? without_the_two(*fresh) : SignalSet{};                 // both may be the same variable of the title
        State& all = state();
        std::lock_guard lock(all.mutex);
        SignalSet& blocked = all.of(t).blocked;
        if (fresh && how != kBlock && how != kUnblock && how != kSet) return kEINVAL;
        if (old) *old = blocked;
        if (!fresh) return 0;
        if (how == kBlock) blocked.add(wanted);
        else if (how == kUnblock) blocked.remove(wanted);
        else blocked = wanted;
    }
    deliver_pending(t);
    return 0;
}

}  // namespace

SignalSet g_interrupting;

int32_t set_mask(int32_t how, const SignalSet* fresh, SignalSet* old) {
    const int32_t error = change(how, fresh, old);
    return error ? posix_error(error) : 0;
}
int32_t set_thread_mask(int32_t how, const SignalSet* fresh, SignalSet* old) { return change(how, fresh, old); }
int32_t block_old(uint32_t mask) {
    SignalSet fresh, old;
    fresh.bits[0] = mask;
    change(kBlock, &fresh, &old);
    return int32_t(old.bits[0]);
}
int32_t set_mask_old(uint32_t mask) {
    SignalSet fresh, old;
    fresh.bits[0] = mask;
    change(kSet, &fresh, &old);
    return int32_t(old.bits[0]);
}

int32_t pending_signals(SignalSet* out) {
    if (!out) return posix_error(kEFAULT);
    Pthread& t = self();
    State& all = state();
    std::lock_guard lock(all.mutex);
    *out = all.of(t).pending;
    return 0;
}

int32_t set_signal_stack(const SignalStack* fresh, SignalStack* old) {
    Pthread& t = self();
    int32_t error = 0;
    {
        const SignalStack wanted = fresh ? *fresh : SignalStack{};
        State& all = state();
        std::lock_guard lock(all.mutex);
        ThreadSignals& mine = all.of(t);
        if (old) {
            *old = mine.stack;
            if (mine.on_stack) old->flags = kStackInUse;
        }
        if (fresh) {
            if (mine.on_stack) error = kEPERM;
            else if (wanted.flags & ~int32_t(kNoStack)) error = kEINVAL;
            else if (wanted.flags & kNoStack) mine.stack = {};
            else if (wanted.bytes < kSmallestStack) error = kENOMEM;
            else mine.stack = {wanted.address, wanted.bytes, 0, 0};
        }
    }
    return error ? posix_error(error) : 0;
}

int32_t empty_set(SignalSet* set) {
    if (!set) return posix_error(kEFAULT);
    *set = {};
    return 0;
}
int32_t fill_set(SignalSet* set) {
    if (!set) return posix_error(kEFAULT);
    for (uint32_t& bits : set->bits) bits = ~0u;
    return 0;
}
int32_t add_to_set(SignalSet* set, int32_t signal) {
    if (!set || !SignalSet::possible(signal)) return posix_error(kEINVAL);
    set->add(signal);
    return 0;
}
int32_t remove_from_set(SignalSet* set, int32_t signal) {
    if (!set || !SignalSet::possible(signal)) return posix_error(kEINVAL);
    set->remove(signal);
    return 0;
}
int32_t is_in_set(const SignalSet* set, int32_t signal) {
    if (!set || !SignalSet::possible(signal)) return posix_error(kEINVAL);
    return set->has(signal);
}

int32_t is_signal_return(const uint64_t*) { return 0; }                     // no frame of the title's stacks is the kernel's own: handlers are called like any function

}  // namespace nue::legacy::ps4::system::exceptions
