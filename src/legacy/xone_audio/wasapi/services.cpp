#include "wasapi/services.hpp"

#include "nue/core.h"
#include "nue_legacy/xone/combase.hpp"

namespace nue::legacy::xone::audio {

Services::~Services() = default;

HResult Services::get(const Guid& iid, const std::shared_ptr<Stream>& stream, void** out) {
    for (const Made& m : made_) if (m.iid == iid) { *out = GuestRef(m.object).detach(); return S_Ok; }
    void* o = make_render_client(iid, stream);
    if (!o) o = make_clock(iid, stream);
    if (!o) o = make_volume(iid, stream);
    if (!o) {
        static constexpr Guid kCapture{0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
        if (iid == kCapture) return kWrongEndpoint;
        NUE_LOGW("xone", "IAudioClient::GetService: %s is not there", text_of(iid).c_str());
        return E_NoInterface;
    }
    made_.push_back({iid, GuestRef::take(o)});
    *out = GuestRef(made_.back().object).detach();
    return S_Ok;
}

}  // namespace nue::legacy::xone::audio
