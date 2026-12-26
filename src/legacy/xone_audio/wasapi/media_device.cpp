// Windows.Media.Devices.MediaDevice: the names of the devices for programs of the Windows Runtime.
#include "nue_legacy/xone/winrt_events.hpp"
#include "wasapi/parts.hpp"

namespace nue::legacy::xone::audio {
namespace {
struct IMediaDeviceStatics;
class MediaDevice final : public RuntimeObject<MediaDevice, Interface<IMediaDeviceStatics>> {
public:
    static constexpr const char* kName = "Windows.Media.Devices.MediaDevice";
    static constexpr Guid kIids[] = {{0xAA2D9A40, 0x909F, 0x4BBA, {0xBF, 0x8B, 0x0C, 0x0D, 0x29, 0x6F, 0x14, 0xF0}}};
    MediaDevice() {
        using M = MediaDevice;
        Interface<IMediaDeviceStatics>::vtable = vtable_named<Interface<IMediaDeviceStatics>, NUE_XONE_IINSPECTABLE(M), &M::GetSelector, &M::GetSelector, &M::GetSelector, &M::GetDefaultAudioCaptureId, &M::GetDefaultAudioRenderId,
            &M::add, &M::remove, &M::add, &M::remove>("IMediaDeviceStatics");
    }
    HResult GetSelector(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view("System.Devices.InterfaceEnabled:=System.StructuredQueryType.Boolean#True")); return S_Ok; }
    HResult GetDefaultAudioCaptureId(int32_t, HString* out) { if (!out) return E_Pointer; *out = nullptr; return S_Ok; }       // the empty text: there is none
    HResult GetDefaultAudioRenderId(int32_t role, HString* out) { if (!out) return E_Pointer; *out = nullptr; if (role < 0 || role > 1) return E_InvalidArg; *out = make_string(std::u16string_view(kEndpoint)); return S_Ok; }
    HResult add(void* handler, int64_t* token) { return changed_.add(handler, token); }                     // never raised: NUE's output follows the machine's device
    HResult remove(int64_t token) { return changed_.remove(token); }
private:
    EventList changed_;
};
}  // namespace

void add_media_device() { add_runtime_class(MediaDevice::kName, [](X64Context&, const Guid& iid, void** out) -> HResult { static auto* m = make<MediaDevice>(); return m->QueryInterface(&iid, out); }); }

}  // namespace nue::legacy::xone::audio
