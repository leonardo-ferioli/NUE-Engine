// KeWaitFor..., NtWaitFor..., KeDelayExecutionThread: the calls that may keep a thread waiting.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
constexpr uint32_t kWaitAll = 0;                                    // WAIT_TYPE; 1 is any

// A mutant that its owner took 2^31 times is an exception for who waits by address, and a status for who has a handle.
NtStatus finish(Kernel& k, X86Context& ctx, NtStatus s) {
    if (s == kStatusMutantLimitExceeded) k.raise(ctx, s);
    return s;
}
void note_reason(Kernel& k, uint32_t reason) { k.ptr<KThread>(k.processor().current().kthread)->WaitReason = uint8_t(reason); }

NtStatus KeWaitForSingleObject(X86Context& ctx, uint32_t object, uint32_t reason, uint8_t mode, uint8_t alertable, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    note_reason(k, reason);
    return finish(k, ctx, k.dispatcher.wait(object, alertable != 0, k.ptr(timeout), mode_of(mode)));
}
NtStatus KeWaitForMultipleObjects(X86Context& ctx, uint32_t count, Guest<uint32_t> objects, uint32_t type, uint32_t reason, uint8_t mode, uint8_t alertable, Guest<int64_t> timeout, uint32_t) {
    Kernel& k = Kernel::of(ctx);
    if (count == 0 || count > kMostWaitObjects) return kStatusInvalidParameter;
    note_reason(k, reason);
    uint32_t of_the_title[kMostWaitObjects];                        // copied: its array may be on the stack of another thread
    for (uint32_t n = 0; n < count; ++n) of_the_title[n] = k.ptr(objects)[n];
    return finish(k, ctx, k.dispatcher.wait({of_the_title, count}, type == kWaitAll, alertable != 0, k.ptr(timeout), mode_of(mode)));
}
NtStatus KeDelayExecutionThread(X86Context& ctx, uint8_t mode, uint8_t alertable, Guest<int64_t> interval) {
    Kernel& k = Kernel::of(ctx);
    constexpr uint32_t kDelayExecution = 4;                         // KWAIT_REASON
    note_reason(k, kDelayExecution);
    return k.dispatcher.delay(alertable != 0, k.ptr(interval), mode_of(mode));
}

NtStatus NtWaitForSingleObjectEx(X86Context& ctx, uint32_t handle, uint8_t mode, uint8_t alertable, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    const Held object(k, handle, ObjectType::Any);
    if (object.status != kStatusSuccess) return object.status;
    return k.dispatcher.wait(k.objects.waitable(object.body), alertable != 0, k.ptr(timeout), mode_of(mode));
}
NtStatus NtWaitForSingleObject(X86Context& ctx, uint32_t handle, uint8_t alertable, Guest<int64_t> timeout) { return NtWaitForSingleObjectEx(ctx, handle, 0, alertable, timeout); }

struct HeldMany {
    Kernel& k;
    uint32_t bodies[kMostWaitObjects] = {}, headers[kMostWaitObjects] = {}, count = 0;
    explicit HeldMany(Kernel& kernel) : k(kernel) {}
    ~HeldMany() { while (count) k.objects.dereference(bodies[--count]); }
    HeldMany(const HeldMany&) = delete;
};
NtStatus NtWaitForMultipleObjectsEx(X86Context& ctx, uint32_t count, Guest<uint32_t> handles, uint32_t type, uint8_t mode, uint8_t alertable, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    if (count == 0 || count > kMostWaitObjects) return kStatusInvalidParameter;
    HeldMany objects(k);
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t body = 0;
        if (const NtStatus s = k.objects.find(k.ptr(handles)[n], ObjectType::Any, body); s != kStatusSuccess) return s;
        k.objects.reference(body);
        objects.bodies[n] = body;
        objects.headers[n] = k.objects.waitable(body);
        ++objects.count;
    }
    return k.dispatcher.wait({objects.headers, count}, type == kWaitAll, alertable != 0, k.ptr(timeout), mode_of(mode));
}

// Signals one object and waits for another in one step: no thread that the first call frees runs before this one waits.
NtStatus NtSignalAndWaitForSingleObjectEx(X86Context& ctx, uint32_t signal, uint32_t wait, uint8_t mode, uint8_t alertable, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    const Held first(k, signal, ObjectType::Any), second(k, wait, ObjectType::Any);
    if (first.status != kStatusSuccess) return first.status;
    if (second.status != kStatusSuccess) return second.status;
    NtStatus s = kStatusObjectTypeMismatch;
    switch (k.objects.type(first.body)) {
        case ObjectType::Event: k.dispatcher.set_event(first.body); s = kStatusSuccess; break;
        case ObjectType::Mutant: s = k.dispatcher.release_mutant(first.body, false); break;
        case ObjectType::Semaphore: s = k.dispatcher.release_semaphore(first.body, 1); break;
        default: break;
    }
    if (s != kStatusSuccess) return s;
    s = k.dispatcher.wait(k.objects.waitable(second.body), alertable != 0, k.ptr(timeout), mode_of(mode));
    k.processor().reschedule();                                     // the second one may have been there already
    return s;
}
}  // namespace

void add_waits(Exports& e) {
    NUE_XBOX_EXPORT(e, KeWaitForSingleObject);
    NUE_XBOX_EXPORT(e, KeWaitForMultipleObjects);
    NUE_XBOX_EXPORT(e, KeDelayExecutionThread);
    NUE_XBOX_EXPORT(e, NtWaitForSingleObject);
    NUE_XBOX_EXPORT(e, NtWaitForSingleObjectEx);
    NUE_XBOX_EXPORT(e, NtWaitForMultipleObjectsEx);
    NUE_XBOX_EXPORT(e, NtSignalAndWaitForSingleObjectEx);
}

}  // namespace nue::legacy::xbox::system::ke
