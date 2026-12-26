// Windows.Xbox.Networking.SecureDeviceAssociationTemplate: how two consoles of a title talk, by the name it has in the title's manifest. There is no other console: the
// template is there with its sockets, and nothing can be associated with it.
#include "module.hpp"
#include "networking/manifest.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::networking {
namespace {
struct ISocket; struct ITemplate; struct ITemplateStatics;

class SocketDescription final : public XboxObject<SocketDescription, Interface<ISocket>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Networking.SecureDeviceSocketDescription";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit SocketDescription(Socket s) : s_(std::move(s)) { Interface<ISocket>::vtable = vtable_partial<Interface<ISocket>, 16, NUE_XONE_IINSPECTABLE(SocketDescription), Unseen{}, Unseen{}, &SocketDescription::get_BoundPort>("ISecureDeviceSocketDescription"); }
    HResult get_BoundPort(uint16_t* out) { return give_value(s_.port, out); }
private:
    const Socket s_;
};

class Template final : public XboxObject<Template, Interface<ITemplate>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Networking.SecureDeviceAssociationTemplate";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit Template(AssociationTemplate t) : t_(std::move(t)) {
        Interface<ITemplate>::vtable = vtable_partial<Interface<ITemplate>, 24, NUE_XONE_IINSPECTABLE(Template), Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{},
                                                      &Template::get_SocketDescription>("ISecureDeviceAssociationTemplate");
    }
    HResult get_SocketDescription(void** out) { return give(make<SocketDescription>(t_.acceptor)->guest(), out); }        // the one a title listens on, or the other: not known
private:
    const AssociationTemplate t_;
};

class Templates final : public XboxObject<Templates, Interface<ITemplateStatics>> {
public:
    static constexpr const char* kName = Template::kName;
    static constexpr Guid kIids[] = {{0x46745A18, 0x697A, 0x47E1, {0xBB, 0x62, 0xCC, 0x71, 0xDE, 0x0F, 0xDD, 0x8C}}};
    Templates() { Interface<ITemplateStatics>::vtable = vtable_partial<Interface<ITemplateStatics>, 12, NUE_XONE_IINSPECTABLE(Templates), &Templates::GetTemplateByName>("ISecureDeviceAssociationTemplateStatics"); }
    HResult GetTemplateByName(HString name, void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        auto t = template_of_title(text_of(name));
        return t ? give(make<Template>(std::move(*t))->guest(), out) : int32_t(0x80070490);     // ERROR_NOT_FOUND; the console's own code is not known. Titles try names in turn
    }
};
}  // namespace
void add_association_template() { add_class<Templates>(); }
}  // namespace nue::legacy::xone::xbox::networking
