// Mutants (Win32's mutexes), by address and by handle.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
void fill_mutant(Kernel& k, uint32_t mutant, bool owned) {
    *k.ptr<KMutant>(mutant) = {};
    fill_header(k, mutant, kMutantObject, sizeof(KMutant), 1);
    if (owned) k.dispatcher.own_mutant(mutant);
}

void KeInitializeMutant(X86Context& ctx, Guest<KMutant> mutant, uint8_t owned) { fill_mutant(Kernel::of(ctx), mutant.address, owned != 0); }
int32_t KeReleaseMutant(X86Context& ctx, Guest<KMutant> mutant, int32_t, uint8_t abandoned, uint8_t wait) {
    Kernel& k = Kernel::of(ctx);
    int32_t before = 0;
    if (const NtStatus s = k.dispatcher.release_mutant(mutant.address, abandoned != 0, &before); s != kStatusSuccess) {
        k.raise(ctx, s);
        return k.ptr(mutant)->Header.SignalState;
    }
    after_signal(k, wait);
    return before;
}

NtStatus NtCreateMutant(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes, uint8_t owned) {
    Kernel& k = Kernel::of(ctx);
    return make_object(k, ObjectType::Mutant, sizeof(KMutant), attributes, handle, [&](uint32_t body) { fill_mutant(k, body, owned != 0); });
}
NtStatus NtReleaseMutant(X86Context& ctx, uint32_t handle, Guest<int32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const Held mutant(k, handle, ObjectType::Mutant);
    if (mutant.status != kStatusSuccess) return mutant.status;
    int32_t before = 0;
    if (const NtStatus s = k.dispatcher.release_mutant(mutant.body, false, &before); s != kStatusSuccess) return s;
    if (previous) *k.ptr(previous) = before;
    k.processor().reschedule();
    return kStatusSuccess;
}
struct MutantBasicInformation { int32_t CurrentCount; uint8_t OwnedByCaller, AbandonedState; };
NtStatus NtQueryMutant(X86Context& ctx, uint32_t handle, Guest<MutantBasicInformation> out) {
    Kernel& k = Kernel::of(ctx);
    const Held mutant(k, handle, ObjectType::Mutant);
    if (mutant.status != kStatusSuccess) return mutant.status;
    const KMutant& m = *k.ptr<KMutant>(mutant.body);
    MutantBasicInformation& to = *k.ptr(out);
    to.CurrentCount = m.Header.SignalState;
    to.OwnedByCaller = m.OwnerThread == k.processor().current().kthread;
    to.AbandonedState = m.Abandoned;
    return kStatusSuccess;
}
}  // namespace

void add_mutants(Kernel& k) {
    // Its last handle went while somebody owned it: it must not stay in that thread's list.
    k.objects.on_delete(ObjectType::Mutant, [&k](uint32_t body) { k.dispatcher.release_mutant(body, true); });
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, KeInitializeMutant);
    NUE_XBOX_EXPORT(e, KeReleaseMutant);
    NUE_XBOX_EXPORT(e, NtCreateMutant);
    NUE_XBOX_EXPORT(e, NtReleaseMutant);
    NUE_XBOX_EXPORT(e, NtQueryMutant);
}

}  // namespace nue::legacy::xbox::system::ke
