// Windows.Networking.Connectivity.NetworkInformation of a machine with its cable in and nothing at the other end: there is a wired adapter with its profile, and no
// profile that reaches the Internet. That is what the layer's network does too (docs/LEGACY_XONE_NET.md): nobody answers.
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_events.hpp"
#include "nue_legacy/xone/winrt_partial.hpp"

namespace nue::legacy::xone {
namespace {
struct INetworkInformationStatics; struct IConnectionProfile; struct INetworkAdapter;
constexpr const char* kProfileSignature = "rc(Windows.Networking.Connectivity.ConnectionProfile;{71ba143c-598e-49d0-84eb-8febaedcc195})";
constexpr Guid kAdapterId{0x6E756500, 0x786F, 0x4E65, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}};       // made up; the same in every run

class Adapter final : public RuntimeObject<Adapter, Interface<INetworkAdapter>> {
public:
    static constexpr const char* kName = "Windows.Networking.Connectivity.NetworkAdapter";
    static constexpr Guid kIids[] = {{0x3B542E03, 0x5388, 0x496C, {0xA8, 0xA3, 0xAF, 0xFD, 0x39, 0xAE, 0xC2, 0xE6}}};
    Adapter() {
        Interface<INetworkAdapter>::vtable = vtable_partial<Interface<INetworkAdapter>, 12, NUE_XONE_IINSPECTABLE(Adapter), &Adapter::get_BitsPerSecond, &Adapter::get_BitsPerSecond, &Adapter::get_IanaInterfaceType,
                                                            Unseen{}, &Adapter::get_NetworkAdapterId>("INetworkAdapter");
    }
    HResult get_BitsPerSecond(uint64_t* out) { if (!out) return E_Pointer; *out = 1'000'000'000; return S_Ok; }
    HResult get_IanaInterfaceType(uint32_t* out) { if (!out) return E_Pointer; *out = 6; return S_Ok; }     // Ethernet
    HResult get_NetworkAdapterId(Guid* out) { if (!out) return E_Pointer; *out = kAdapterId; return S_Ok; }
};

class Profile final : public RuntimeObject<Profile, Interface<IConnectionProfile>> {
public:
    static constexpr const char* kName = "Windows.Networking.Connectivity.ConnectionProfile";
    static constexpr Guid kIids[] = {{0x71BA143C, 0x598E, 0x49D0, {0x84, 0xEB, 0x8F, 0xEB, 0xAE, 0xDC, 0xC1, 0x95}}};
    Profile() {
        Interface<IConnectionProfile>::vtable = vtable_partial<Interface<IConnectionProfile>, 15, NUE_XONE_IINSPECTABLE(Profile), &Profile::get_ProfileName, &Profile::GetNetworkConnectivityLevel, &Profile::GetNetworkNames,
                                                               Unseen{}, Unseen{}, &Profile::get_NetworkAdapter>("IConnectionProfile");
    }
    HResult get_ProfileName(HString* out) { if (!out) return E_Pointer; *out = make_string("Ethernet"); return S_Ok; }
    HResult GetNetworkConnectivityLevel(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }                 // None
    HResult GetNetworkNames(void** out) { if (!out) return E_Pointer; *out = make<VectorView<StringItem>>(collection("string", "String"), std::vector<std::u16string>{})->guest(); return S_Ok; }
    HResult get_NetworkAdapter(void** out) { if (!out) return E_Pointer; *out = make<Adapter>()->guest(); return S_Ok; }
};

class Information final : public RuntimeObject<Information, Interface<INetworkInformationStatics>> {
public:
    static constexpr const char* kName = "Windows.Networking.Connectivity.NetworkInformation";
    static constexpr Guid kIids[] = {{0x5074F851, 0x950D, 0x4165, {0x9C, 0x15, 0x36, 0x56, 0x19, 0x48, 0x1E, 0xEA}}};
    Information() {
        using N = Information;
        Interface<INetworkInformationStatics>::vtable = vtable_partial<Interface<INetworkInformationStatics>, 14, NUE_XONE_IINSPECTABLE(N), &N::GetConnectionProfiles, &N::GetInternetConnectionProfile,
                                                                       Unseen{}, Unseen{}, Unseen{}, Unseen{}, &N::add_NetworkStatusChanged, &N::remove_NetworkStatusChanged>("INetworkInformationStatics");
    }
    HResult GetConnectionProfiles(void** out) {
        if (!out) return E_Pointer;
        std::vector<GuestRef> one;
        one.push_back(GuestRef::take(make<Profile>()->guest()));
        *out = make<VectorView<ObjectItem>>(collection(kProfileSignature, Profile::kName), std::move(one))->guest();
        return S_Ok;
    }
    HResult GetInternetConnectionProfile(void** out) { if (!out) return E_Pointer; *out = nullptr; return S_Ok; }
    HResult add_NetworkStatusChanged(void* handler, int64_t* token) { return changed_.add(handler, token); }                // it never does
    HResult remove_NetworkStatusChanged(int64_t token) { return changed_.remove(token); }
private:
    EventList changed_;
};
}  // namespace

namespace network {
void add_information() { add_runtime_class(Information::kName, [](X64Context&, const Guid& iid, void** out) -> HResult { static auto* f = make<Information>(); return f->QueryInterface(&iid, out); }); }
}  // namespace network
}  // namespace nue::legacy::xone
