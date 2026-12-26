// Windows.Xbox.Services.XboxLiveConfiguration: how the title is known to the service. It comes from the program's configuration; nobody is asked.
#include "module.hpp"
#include "nue_legacy/xone/system.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::services {
namespace {
struct IXboxLiveConfigurationStatics;
class XboxLiveConfiguration final : public XboxObject<XboxLiveConfiguration, Interface<IXboxLiveConfigurationStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Services.XboxLiveConfiguration";
    static constexpr Guid kIids[] = {{0x00193376, 0x6A84, 0x4C67, {0x84, 0xA5, 0x3B, 0x8A, 0x8A, 0xAE, 0xA7, 0x12}}};
    XboxLiveConfiguration() {
        using X = XboxLiveConfiguration;
        Interface<IXboxLiveConfigurationStatics>::vtable = vtable_partial<Interface<IXboxLiveConfigurationStatics>, 12, NUE_XONE_IINSPECTABLE(X), Unseen{}, Unseen{}, &X::get_PrimaryServiceConfigId>("IXboxLiveConfigurationStatics");
    }
    HResult get_PrimaryServiceConfigId(HString* out) { return give_text(configuration().service_config_id, out); }
};
}  // namespace
void add_configuration() { add_class<XboxLiveConfiguration>(); }
}  // namespace nue::legacy::xone::xbox::services
