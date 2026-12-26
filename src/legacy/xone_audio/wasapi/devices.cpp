// MMDeviceEnumerator, IMMDevice and IMMDeviceCollection: the console has one place where a title's sound goes.
#include "wasapi/parts.hpp"

#include "nue/core.h"

#include <mutex>
#include <string_view>
#include <vector>

namespace nue::legacy::xone::audio {
namespace {
struct IMMDevice; struct IMMEndpoint; struct IMMDeviceCollection; struct IMMDeviceEnumerator;
constexpr HResult kNotFound = int32_t(0x80070490);          // ERROR_NOT_FOUND: there is no device of that kind
enum : uint32_t { kRender = 0, kCapture = 1, kAll = 2 };

class Device final : public Object<Device, Interface<IMMDevice>, Interface<IMMEndpoint>> {
public:
    static constexpr Guid kIids[] = {{0xD666063F, 0x1587, 0x4E43, {0x81, 0xF1, 0xB9, 0x48, 0xE8, 0x07, 0x36, 0x3F}}, {0x1BE09788, 0x6894, 0x4089, {0x85, 0x86, 0x9A, 0x2A, 0x6C, 0x26, 0x5A, 0xC5}}};
    Device() {
        Interface<IMMDevice>::vtable = vtable_named<Interface<IMMDevice>, NUE_XONE_IUNKNOWN(Device), &Device::Activate, &Device::OpenPropertyStore, &Device::GetId, &Device::GetState>("IMMDevice");
        Interface<IMMEndpoint>::vtable = vtable_named<Interface<IMMEndpoint>, NUE_XONE_IUNKNOWN(Device), &Device::GetDataFlow>("IMMEndpoint");
    }
    HResult Activate(const Guid* iid, uint32_t, const void*, void** out) { if (!iid || !out) return E_Pointer; return activate_client(*iid, out); }
    HResult OpenPropertyStore(uint32_t, void** out) { if (!out) return E_Pointer; *out = nullptr; NUE_LOGW("xone", "IMMDevice::OpenPropertyStore is not there yet"); return E_NotImpl; }
    HResult GetId(void** out) { if (!out) return E_Pointer; *out = task_copy(kEndpoint, sizeof kEndpoint); return *out ? S_Ok : E_OutOfMemory; }
    HResult GetState(uint32_t* out) { if (!out) return E_Pointer; *out = 1; return S_Ok; }                 // DEVICE_STATE_ACTIVE
    HResult GetDataFlow(uint32_t* out) { if (!out) return E_Pointer; *out = kRender; return S_Ok; }
};

class Collection final : public Object<Collection, Interface<IMMDeviceCollection>> {
public:
    static constexpr Guid kIids[] = {{0x0BD7A1BE, 0x7A1A, 0x44DB, {0x83, 0x97, 0xCC, 0x53, 0x92, 0x38, 0x7B, 0x5E}}};
    explicit Collection(uint32_t count) : count_(count) { vtable = vtable_named<Interface<IMMDeviceCollection>, NUE_XONE_IUNKNOWN(Collection), &Collection::GetCount, &Collection::Item>("IMMDeviceCollection"); }
    HResult GetCount(uint32_t* out) { if (!out) return E_Pointer; *out = count_; return S_Ok; }
    HResult Item(uint32_t index, void** out) { if (!out) return E_Pointer; *out = nullptr; return index < count_ ? give_endpoint(out) : E_InvalidArg; }
private:
    const uint32_t count_;
};

// The console's own version of this interface has more methods after the public ones. Two are known from what titles do with them: one gives two numbers of
// channels (a title that finds more than two makes surround sound), and the other takes an object whose fourth function gets the same two when they change.
class Enumerator final : public Object<Enumerator, Interface<IMMDeviceEnumerator>> {
public:
    Enumerator() {
        using E = Enumerator;
        vtable = vtable_named<Interface<IMMDeviceEnumerator>, NUE_XONE_IUNKNOWN(E), &E::EnumAudioEndpoints, &E::GetDefaultAudioEndpoint, &E::GetDevice, &E::RegisterEndpointNotificationCallback,
            &E::UnregisterEndpointNotificationCallback, &E::GetOutputChannels, &E::RegisterOutputChanges, &E::UnregisterOutputChanges>("IMMDeviceEnumerator");
    }
    void* query(const Guid& iid) {
        static constexpr Guid kPublic{0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}}, kConsole{0x8B557ADC, 0x555E, 0x47A0, {0xB2, 0x23, 0x43, 0x47, 0x7E, 0x48, 0x1D, 0xAD}};
        return iid == kIidUnknown || iid == kPublic || iid == kConsole ? guest() : nullptr;
    }
    HResult EnumAudioEndpoints(uint32_t flow, uint32_t states, void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        if (flow > kAll || !states || (states & ~0xFu)) return E_InvalidArg;
        *out = make<Collection>(flow != kCapture && (states & 1) ? 1u : 0u)->guest();
        return S_Ok;
    }
    HResult GetDefaultAudioEndpoint(uint32_t flow, uint32_t role, void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        if (flow > kCapture || role > 2) return E_InvalidArg;
        return flow == kRender ? give_endpoint(out) : kNotFound;
    }
    HResult GetDevice(const char16_t* id, void** out) {
        if (!id || !out) return E_Pointer;
        *out = nullptr;
        return std::u16string_view(id) == kEndpoint ? give_endpoint(out) : E_InvalidArg;
    }
    // The device never changes for the title: NUE's output follows the machine's.
    HResult RegisterEndpointNotificationCallback(void* callback) { return hold(callback); }
    HResult UnregisterEndpointNotificationCallback(void* callback) { return drop(callback); }
    HResult GetOutputChannels(uint32_t* a, uint32_t* b) { if (!a || !b) return E_Pointer; *a = *b = mix_channels(); return S_Ok; }
    HResult RegisterOutputChanges(void* callback) { return hold(callback); }
    HResult UnregisterOutputChanges(void* callback) { return drop(callback); }
private:
    HResult hold(void* callback) {
        if (!callback) return E_Pointer;
        GuestRef r = GuestRef::share(callback);
        std::lock_guard lock(mutex_);
        callbacks_.push_back(std::move(r));
        return S_Ok;
    }
    HResult drop(void* callback) {
        if (!callback) return E_Pointer;
        GuestRef last;                                      // let go outside the lock: it calls the title
        std::lock_guard lock(mutex_);
        for (size_t i = 0; i < callbacks_.size(); ++i) if (callbacks_[i].get() == callback) { last = std::move(callbacks_[i]); callbacks_.erase(callbacks_.begin() + ptrdiff_t(i)); return S_Ok; }
        return kNotFound;
    }
    std::mutex mutex_;
    std::vector<GuestRef> callbacks_;
};
HResult make_enumerator(X64Context&, void* outer, const Guid& iid, void** out) {
    if (outer) return Class_E_NoAggregation;
    Enumerator* e = make<Enumerator>();
    const HResult r = e->QueryInterface(&iid, out);
    e->Release();
    return r;
}
}  // namespace

HResult give_endpoint(void** out) { static auto* d = make<Device>(); d->AddRef(); *out = d->guest(); return S_Ok; }
void add_devices() { add_com_class({0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, &make_enumerator); }

}  // namespace nue::legacy::xone::audio
