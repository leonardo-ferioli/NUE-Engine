// mmdevapi.dll: ActivateAudioInterfaceAsync, which is how a title of the store asks for IAudioClient, and the function that keeps the sound's threads in their cores.
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/winrt.hpp"
#include "wasapi/parts.hpp"

#include "nue/core.h"

#include <string_view>
#include <thread>

namespace nue::legacy::xone::audio {
namespace {
struct IActivationOperation;
class Operation final : public Object<Operation, Interface<IActivationOperation>> {
public:
    Operation(HResult code, GuestRef result) : code_(code), result_(std::move(result)) { vtable = vtable_named<Interface<IActivationOperation>, NUE_XONE_IUNKNOWN(Operation), &Operation::GetActivateResult>("IActivateAudioInterfaceAsyncOperation"); }
    void* query(const Guid& iid) {
        static constexpr Guid kOperation{0x72A22D78, 0xCDE4, 0x431D, {0xB8, 0xCC, 0x84, 0x3A, 0x71, 0x19, 0x9B, 0x6D}};
        return iid == kIidUnknown || iid == kOperation || iid == kIidAgileObject ? guest() : nullptr;
    }
    HResult GetActivateResult(HResult* code, void** out) { if (!code || !out) return E_Pointer; *code = code_; *out = GuestRef(result_).detach(); return S_Ok; }
private:
    const HResult code_;
    const GuestRef result_;
};

std::atomic<uint64_t> g_affinity{0x3F};
uint64_t SetWasapiThreadAffinityMask(uint64_t mask) { return mask ? g_affinity.exchange(mask) : 0; }

HResult ActivateAudioInterfaceAsync(X64Context& c, const char16_t* path, const Guid* iid, const void*, void* handler, void** out) {
    if (!path || !iid || !handler || !out) return E_Pointer;
    *out = nullptr;
    static constexpr Guid kHandler{0x41D949AB, 0x9862, 0x444A, {0x80, 0xF6, 0xC2, 0x61, 0x33, 0x4D, 0xA5, 0xEB}};
    void *agile = nullptr, *callback = nullptr;
    if (query_interface(c, handler, kIidAgileObject, &agile) < 0) return E_IllegalMethodCall;               // it is called on another thread
    release(c, agile);
    if (const HResult r = query_interface(c, handler, kHandler, &callback); r < 0) return r;
    void* client = nullptr;
    static constexpr char16_t kDefaultRender[] = u"{E6327CAD-DCEC-4949-AE8A-991E976A79D2}";                 // DEVINTERFACE_AUDIO_RENDER: the default one
    const std::u16string_view name(path);
    const HResult made = name == kEndpoint || name == kDefaultRender ? activate_client(*iid, &client) : hresult_from_win32(2);
    Operation* o = make<Operation>(made, GuestRef::take(client));
    o->AddRef();
    *out = o->guest();
    std::thread([o, callback] {
        nue_thread_set_current_name("guest audio start");
        X64Context& mine = current();
        call_method<HResult>(mine, callback, 3, o->guest());                                               // ActivateCompleted
        release(mine, callback);
        o->Release();
    }).detach();
    return S_Ok;
}

const Export kExports[] = {
    NUE_XONE_EXPORT("mmdevapi.dll", ActivateAudioInterfaceAsync),
    NUE_XONE_ACCEPTED("mmdevapi.dll", SetWasapiThreadAffinityMask, "remembers the mask; the machine places the threads"),
};
}  // namespace

void add_activation() { add_library("mmdevapi.dll", kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::audio
