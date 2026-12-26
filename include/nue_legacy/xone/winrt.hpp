// Windows Runtime objects made by the host, and the classes a title activates by name.
//
//   struct IClock;                                                             // only a name
//   class Clock final : public RuntimeObject<Clock, Interface<IClock>> {
//   public:
//       static constexpr const char* kName = "Windows.Example.Clock";
//       static constexpr Guid kIids[] = {{0x..., 0x..., 0x..., {...}}};        // one per interface, in order
//       Clock() { Interface<IClock>::vtable = xone::vtable_named<Interface<IClock>, NUE_XONE_IINSPECTABLE(Clock), &Clock::get_Now>("IClock"); }
//       HResult get_Now(int64_t* out);
//   };
//   add_runtime_class("Windows.Example.Clock", &make_clock_factory);           // static HResult make_clock_factory(X64Context&, const Guid& iid, void** out)
#pragma once
#include "nue_legacy/xone/combase.hpp"

#include <mutex>

namespace nue::legacy::xone {

inline constexpr Guid kIidInspectable{0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
inline constexpr Guid kIidAgileObject{0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
inline constexpr Guid kIidActivationFactory{0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

HResult give_iids(const Guid* iids, uint32_t count, uint32_t* out_count, Guid** out);          // for GetIids: memory of CoTaskMemAlloc

// The identifier of a generic interface with its arguments, by the documented rule: "pinterface({61c17706-2d65-11e0-9ae8-d48564015472};i4)" is IReference<int>.
Guid generic_iid(std::string_view signature);

// What Platform::WeakReference keeps: it says whether the object is still there, and gives a reference to it.
struct IWeakReference; struct IWeakReferenceSource;
inline constexpr Guid kIidWeakReference{0x00000037, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, kIidWeakReferenceSource{0x00000038, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
class WeakReference final : public Object<WeakReference, Interface<IWeakReference>> {
public:
    static constexpr Guid kIids[] = {kIidWeakReference};
    using Resolver = HResult (*)(void* target, const Guid* iid, void** out);        // S_Ok and null when it is going away
    WeakReference(void* target, Resolver resolver);
    HResult Resolve(const Guid* iid, void** out);
    void forget() { std::lock_guard lock(mutex_); target_ = nullptr; }              // from the destructor of the target
private:
    std::recursive_mutex mutex_;
    void* target_;
    Resolver resolver_;
};

template <class Self, class First, class... More> class RuntimeObject : public Object<Self, First, More..., Interface<IWeakReferenceSource>> {
public:
    void* query(const Guid& iid) {
        if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject) return static_cast<First*>(this);
        if (iid == kIidWeakReferenceSource) return static_cast<Interface<IWeakReferenceSource>*>(this);
        void* found = nullptr;
        unsigned i = 0;
        const auto test = [&](void* pointer) { if (!found && Self::kIids[i] == iid) found = pointer; ++i; };
        test(static_cast<First*>(this));
        (test(static_cast<More*>(this)), ...);
        return found;
    }
    HResult GetWeakReference(void** out) {
        if (!out) return E_Pointer;
        WeakReference* w = weak_.load(std::memory_order_acquire);
        if (!w) {
            w = make<WeakReference>(static_cast<Self*>(this), [](void* target, const Guid* iid, void** out) -> HResult {
                Self* self = static_cast<Self*>(target);
                if (!self->AddRefIfAlive()) { *out = nullptr; return S_Ok; }
                const HResult r = self->QueryInterface(iid, out);
                self->Release();
                return r;
            });
            WeakReference* other = nullptr;
            if (!weak_.compare_exchange_strong(other, w, std::memory_order_acq_rel)) { w->Release(); w = other; }
        }
        w->AddRef();
        *out = w->guest();
        return S_Ok;
    }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(Self::kIids, uint32_t(std::size(Self::kIids)), count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(Self::kName)); return S_Ok; }
    HResult GetTrustLevel(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }
protected:
    RuntimeObject() { Interface<IWeakReferenceSource>::vtable = xone::vtable_named<Interface<IWeakReferenceSource>, NUE_XONE_IUNKNOWN(Self), &RuntimeObject::GetWeakReference>("IWeakReferenceSource"); }
    ~RuntimeObject() { if (WeakReference* w = weak_.load(std::memory_order_acquire)) { w->forget(); w->Release(); } }
private:
    std::atomic<WeakReference*> weak_{nullptr};
};
#define NUE_XONE_IINSPECTABLE(T) &T::QueryInterface, &T::AddRef, &T::Release, &T::GetIids, &T::GetRuntimeClassName, &T::GetTrustLevel

// What a title gets for a class name: its factory (IActivationFactory and the interfaces of its static members and constructors). The last one added wins.
// Classes that nobody added are looked for in the title's own libraries (DllGetActivationFactory); then the title gets REGDB_E_CLASSNOTREG and the log says it.
using RuntimeClassFactory = HResult (*)(X64Context& c, const Guid& iid, void** out);
void add_runtime_class(const char* name, RuntimeClassFactory factory);
HResult get_activation_factory(X64Context& c, std::u16string_view name, const Guid& iid, void** out);

}  // namespace nue::legacy::xone
