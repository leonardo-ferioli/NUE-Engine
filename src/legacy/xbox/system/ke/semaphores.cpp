// Semaphores, by address and by handle.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
void fill_semaphore(Kernel& k, uint32_t semaphore, int32_t count, int32_t limit) {
    fill_header(k, semaphore, kSemaphoreObject, sizeof(KSemaphore), count);
    k.ptr<KSemaphore>(semaphore)->Limit = limit;
}

void KeInitializeSemaphore(X86Context& ctx, Guest<KSemaphore> semaphore, int32_t count, int32_t limit) { fill_semaphore(Kernel::of(ctx), semaphore.address, count, limit); }
int32_t KeReleaseSemaphore(X86Context& ctx, Guest<KSemaphore> semaphore, int32_t increment, int32_t adjustment, uint8_t wait) {
    Kernel& k = Kernel::of(ctx);
    int32_t before = 0;
    if (const NtStatus s = k.dispatcher.release_semaphore(semaphore.address, adjustment, &before, increment); s != kStatusSuccess) {
        k.raise(ctx, s);
        return k.ptr(semaphore)->Header.SignalState;
    }
    after_signal(k, wait);
    return before;
}

NtStatus NtCreateSemaphore(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes, int32_t count, int32_t limit) {
    Kernel& k = Kernel::of(ctx);
    if (limit <= 0 || count < 0 || count > limit) return kStatusInvalidParameter;
    return make_object(k, ObjectType::Semaphore, sizeof(KSemaphore), attributes, handle, [&](uint32_t body) { fill_semaphore(k, body, count, limit); });
}
NtStatus NtReleaseSemaphore(X86Context& ctx, uint32_t handle, int32_t count, Guest<int32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    if (count <= 0) return kStatusInvalidParameter;
    const Held semaphore(k, handle, ObjectType::Semaphore);
    if (semaphore.status != kStatusSuccess) return semaphore.status;
    int32_t before = 0;
    if (const NtStatus s = k.dispatcher.release_semaphore(semaphore.body, count, &before, 1); s != kStatusSuccess) return s;
    if (previous) *k.ptr(previous) = before;
    k.processor().reschedule();
    return kStatusSuccess;
}
struct SemaphoreBasicInformation { int32_t CurrentCount, MaximumCount; };
NtStatus NtQuerySemaphore(X86Context& ctx, uint32_t handle, Guest<SemaphoreBasicInformation> out) {
    Kernel& k = Kernel::of(ctx);
    const Held semaphore(k, handle, ObjectType::Semaphore);
    if (semaphore.status != kStatusSuccess) return semaphore.status;
    const KSemaphore& s = *k.ptr<KSemaphore>(semaphore.body);
    *k.ptr(out) = {s.Header.SignalState, s.Limit};
    return kStatusSuccess;
}
}  // namespace

void add_semaphores(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeSemaphore);
    NUE_XBOX_EXPORT(e, KeReleaseSemaphore);
    NUE_XBOX_EXPORT(e, NtCreateSemaphore);
    NUE_XBOX_EXPORT(e, NtReleaseSemaphore);
    NUE_XBOX_EXPORT(e, NtQuerySemaphore);
}

}  // namespace nue::legacy::xbox::system::ke
