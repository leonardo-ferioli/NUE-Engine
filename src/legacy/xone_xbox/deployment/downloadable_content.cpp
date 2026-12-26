// Windows.Xbox.Management.Deployment.DownloadableContentPackageManager: what is installed next to the title. Nothing is, and nothing gets installed.
#include "module.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::deployment {
namespace {
struct IActivationFactory; struct IManager; struct IManager2;

class Manager final : public XboxObject<Manager, Interface<IManager>, Interface<IManager2>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.DownloadableContentPackageManager";
    static constexpr Guid kIids[] = {kIidNotKnown, {0x971FEAAF, 0x98F8, 0x4038, {0xB8, 0xC1, 0x3A, 0x5F, 0x1A, 0x04, 0x3B, 0x97}}};
    Manager() {
        Interface<IManager>::vtable = vtable_partial<Interface<IManager>, 16, NUE_XONE_IINSPECTABLE(Manager)>("IDownloadableContentPackageManager");
        Interface<IManager2>::vtable = vtable_partial<Interface<IManager2>, 16, NUE_XONE_IINSPECTABLE(Manager), &Manager::FindPackages, &Manager::add_Installed, &Manager::remove_Installed>("IDownloadableContentPackageManager2");
    }
    HResult FindPackages(int32_t, void** out) {
        return give(make<VectorView<ObjectItem>>(collection("rc(Windows.Xbox.Management.Deployment.DownloadableContentPackage;{00000000-0000-0000-0000-000000000001})", "Windows.Xbox.Management.Deployment.DownloadableContentPackage"),
                                                 std::vector<GuestRef>{})->guest(), out);
    }
    HResult add_Installed(void* handler, int64_t* token) { return installed_.add(handler, token); }
    HResult remove_Installed(int64_t token) { return installed_.remove(token); }
private:
    EventList installed_;
};

class ManagerFactory final : public XboxObject<ManagerFactory, Interface<IActivationFactory>> {
public:
    static constexpr const char* kName = Manager::kName;
    static constexpr Guid kIids[] = {kIidActivationFactory};
    ManagerFactory() { Interface<IActivationFactory>::vtable = vtable_named<Interface<IActivationFactory>, NUE_XONE_IINSPECTABLE(ManagerFactory), &ManagerFactory::ActivateInstance>("IActivationFactory"); }
    HResult ActivateInstance(void** out) { return give(make<Manager>()->guest(), out); }
};
}  // namespace
void add_downloadable_content() { add_class<ManagerFactory>(); }
}  // namespace nue::legacy::xone::xbox::deployment
