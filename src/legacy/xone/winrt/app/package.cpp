// The title's package (Windows.ApplicationModel.Package) and the console's service that brings its pieces ("chunks") while it is already running. Here the
// whole package is on the disk before the title starts, so every piece is there and nothing is ever on its way.
//
// The interfaces of the transfer exist only on the console. What each place answers comes from what titles do with it.
#include "winrt/app/app.hpp"

#include "kernel/kernel.hpp"
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_partial.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::xone::app {
namespace {
struct IPackage; struct IPackageId; struct IPackageStatics; struct ITransferManager; struct ITransferManagerStatics; struct ITransferWatcher; struct ITransferWatcherStatics; struct IChunkCompleted;

HResult text(std::string_view s, HString* out) { if (!out) return E_Pointer; *out = make_string(s); return S_Ok; }
HResult not_yet(const char* what, void** out) { if (!out) return E_Pointer; *out = nullptr; NUE_LOGW("xone", "%s is not there yet", what); return E_NotImpl; }

struct Version { uint16_t major, minor, build, revision; };
class PackageId final : public RuntimeObject<PackageId, Interface<IPackageId>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.PackageId";
    static constexpr Guid kIids[] = {{0x1ADB665E, 0x37C7, 0x4790, {0x99, 0x80, 0xDD, 0x7A, 0xE7, 0x4E, 0x8B, 0xB2}}};
    PackageId() {
        using P = PackageId;
        Interface<IPackageId>::vtable = vtable_named<Interface<IPackageId>, NUE_XONE_IINSPECTABLE(P), &P::get_Name, &P::get_Version, &P::get_Architecture, &P::get_ResourceId, &P::get_Publisher, &P::get_PublisherId, &P::get_FullName, &P::get_FamilyName>("IPackageId");
    }
    HResult get_Name(HString* out) { return text(configuration().package_name, out); }
    HResult get_Version(Version* out) { if (!out) return E_Pointer; const uint16_t* v = configuration().package_version; *out = {v[0], v[1], v[2], v[3]}; return S_Ok; }
    HResult get_Architecture(int32_t* out) { if (!out) return E_Pointer; *out = 9; return S_Ok; }        // X64: what the title was built for
    HResult get_ResourceId(HString* out) { return text("", out); }
    HResult get_Publisher(HString* out) { return text(configuration().package_publisher, out); }
    HResult get_PublisherId(HString* out) { return text(publisher(), out); }
    HResult get_FullName(HString* out) {
        const uint16_t* v = configuration().package_version;
        return text(configuration().package_name + "_" + std::to_string(v[0]) + "." + std::to_string(v[1]) + "." + std::to_string(v[2]) + "." + std::to_string(v[3]) + "_x64__" + publisher(), out);
    }
    HResult get_FamilyName(HString* out) { return text(configuration().package_family, out); }
private:
    static std::string publisher() { const std::string& f = configuration().package_family; const size_t at = f.rfind('_'); return at == std::string::npos ? "" : f.substr(at + 1); }
};

class Package final : public RuntimeObject<Package, Interface<IPackage>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.Package";
    static constexpr Guid kIids[] = {{0x163C792F, 0xBD75, 0x413C, {0xBF, 0x23, 0xB1, 0xFE, 0x7B, 0x95, 0xD8, 0x25}}};
    Package() { Interface<IPackage>::vtable = vtable_named<Interface<IPackage>, NUE_XONE_IINSPECTABLE(Package), &Package::get_Id, &Package::get_InstalledLocation, &Package::get_IsFramework, &Package::get_Dependencies>("IPackage"); }
    HResult get_Id(void** out) { if (!out) return E_Pointer; *out = make<PackageId>()->guest(); return S_Ok; }
    HResult get_InstalledLocation(void** out) { return not_yet("Package.InstalledLocation", out); }
    HResult get_IsFramework(bool* out) { if (!out) return E_Pointer; *out = false; return S_Ok; }
    HResult get_Dependencies(void** out) { return not_yet("Package.Dependencies", out); }
};
Package& package() { static auto* p = make<Package>(); return *p; }
class PackageFactory final : public RuntimeObject<PackageFactory, Interface<IPackageStatics>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.Package";
    static constexpr Guid kIids[] = {{0x4E534BDF, 0x2960, 0x4878, {0x97, 0xA4, 0x96, 0x24, 0xDE, 0xB7, 0x2F, 0x2D}}};
    PackageFactory() { Interface<IPackageStatics>::vtable = vtable_named<Interface<IPackageStatics>, NUE_XONE_IINSPECTABLE(PackageFactory), &PackageFactory::get_Current>("IPackageStatics"); }
    HResult get_Current(void** out) { if (!out) return E_Pointer; package().AddRef(); *out = package().guest(); return S_Ok; }
};

// Titles only use the interface that the factory gives them; its identifier is not known, so nobody can ask for it by that.
constexpr Guid kIidNotKnown{0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 1}};
class TransferManager final : public RuntimeObject<TransferManager, Interface<ITransferManager>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.PackageTransferManager";
    static constexpr Guid kIids[] = {kIidNotKnown};
    TransferManager() {
        using T = TransferManager;
        Interface<ITransferManager>::vtable = vtable_named<Interface<ITransferManager>, NUE_XONE_IINSPECTABLE(T), &T::set_order, &T::is_here, &T::are_here, &T::unknown, &T::get_status>("PackageTransferManager");
    }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(nullptr, 0, count, out); }
    HResult set_order(void*, int32_t) { return S_Ok; }                                  // which pieces should come first
    HResult is_here(uint32_t, bool* out) { if (!out) return E_Pointer; *out = true; return S_Ok; }
    HResult are_here(void* chunks, bool* out) { if (!chunks || !out) return E_Pointer; *out = true; return S_Ok; }
    HResult unknown() { NUE_LOGW("xone", "PackageTransferManager: the title calls its place 9, which nobody has seen used"); return E_NotImpl; }
    HResult get_status(int32_t* out) { if (!out) return E_Pointer; *out = kDone; return S_Ok; }
private:
    static constexpr int32_t kDone = 2;                         // with 1 and 3 a title asks for an order, because something is still coming; with 0 and 2 it does not
};
class TransferManagerFactory final : public RuntimeObject<TransferManagerFactory, Interface<ITransferManagerStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.PackageTransferManager";
    static constexpr Guid kIids[] = {{0xD6CF4CAE, 0x9EB1, 0x4CBE, {0xB4, 0x26, 0x7E, 0x75, 0xD4, 0x29, 0xF8, 0x46}}};
    TransferManagerFactory() { Interface<ITransferManagerStatics>::vtable = vtable_named<Interface<ITransferManagerStatics>, NUE_XONE_IINSPECTABLE(TransferManagerFactory), &TransferManagerFactory::get_Current>("PackageTransferManager statics"); }
    HResult get_Current(void** out) { if (!out) return E_Pointer; static auto* m = make<TransferManager>(); m->AddRef(); *out = m->guest(); return S_Ok; }
};

class ChunkCompleted final : public RuntimeObject<ChunkCompleted, Interface<IChunkCompleted>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.ChunkCompletedEventArgs";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit ChunkCompleted(uint32_t chunk) : chunk_(chunk) { Interface<IChunkCompleted>::vtable = vtable_partial<Interface<IChunkCompleted>, 12, NUE_XONE_IINSPECTABLE(ChunkCompleted), &ChunkCompleted::get_ChunkId>("ChunkCompletedEventArgs"); }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(nullptr, 0, count, out); }
    HResult get_ChunkId(uint32_t* out) { if (!out) return E_Pointer; *out = chunk_; return S_Ok; }
private:
    const uint32_t chunk_;
};

// Tells of the pieces that are complete. Whoever starts to listen hears at once of the ones that already are, which here is all: titles keep a list of what is installed
// with only this and the manager's answers, and what is in neither counts as missing. That the console does so is deduced from such a title; it is written nowhere.
class TransferWatcher final : public RuntimeObject<TransferWatcher, Interface<ITransferWatcher>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.PackageTransferWatcher";
    static constexpr Guid kIids[] = {{0xE74B8E43, 0xBA51, 0x4B09, {0xAD, 0x3F, 0x01, 0xBA, 0xFF, 0x31, 0xF9, 0x34}}};
    explicit TransferWatcher(std::vector<uint32_t> chunks) : chunks_(std::move(chunks)) {
        using T = TransferWatcher;
        Interface<ITransferWatcher>::vtable = vtable_named<Interface<ITransferWatcher>, NUE_XONE_IINSPECTABLE(T), &T::unknown, &T::add, &T::remove>("PackageTransferWatcher");
    }
    HResult unknown() { NUE_LOGW("xone", "PackageTransferWatcher: the title calls its place 6, which nobody has seen used"); return E_NotImpl; }
    HResult add(void* handler, int64_t* token) {
        const HResult r = arrived_.add(handler, token);
        if (r < 0 || chunks_.empty()) return r;
        // On a thread of the layer, as the title may hold a lock that its handler takes. The new handler alone hears it, until it is removed.
        kernel::run_async([this, token = *token, kept = GuestRef::share(guest())] {
            X64Context& c = current();
            for (const uint32_t chunk : chunks_) if (!arrived_.raise_to(c, token, guest(), GuestRef::take(make<ChunkCompleted>(chunk)->guest()).get())) break;
        });
        return r;
    }
    HResult remove(int64_t token) { return arrived_.remove(token); }
private:
    const std::vector<uint32_t> chunks_;
    EventList arrived_;
};
class TransferWatcherFactory final : public RuntimeObject<TransferWatcherFactory, Interface<ITransferWatcherStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Management.Deployment.PackageTransferWatcher";
    static constexpr Guid kIids[] = {{0xA306E506, 0x12F9, 0x460A, {0xB0, 0xAE, 0x50, 0xBA, 0x32, 0x8C, 0x78, 0x6C}}};
    TransferWatcherFactory() { Interface<ITransferWatcherStatics>::vtable = vtable_named<Interface<ITransferWatcherStatics>, NUE_XONE_IINSPECTABLE(TransferWatcherFactory), &TransferWatcherFactory::of_chunks, &TransferWatcherFactory::of_package>("PackageTransferWatcher statics"); }
    // Of the pieces that the title names, all of them: the manager says that any piece is there, and a watcher that kept quiet about one would have the title wait for ever.
    HResult of_chunks(void* package, void* chunks, void** out) {
        static const Guid kIterable = generic_iid("pinterface({faa585ea-6214-4217-afda-7f46de5869b3};u4)");
        if (!package || !chunks || !out) return E_Pointer;
        *out = nullptr;
        std::vector<uint32_t> named;
        const HResult r = each<uint32_t>(current(), chunks, kIterable, [&](uint32_t chunk) { if (std::find(named.begin(), named.end(), chunk) == named.end()) named.push_back(chunk); return S_Ok; });
        if (r < 0) return r;
        *out = make<TransferWatcher>(std::move(named))->guest();
        return S_Ok;
    }
    HResult of_package(void* package, void** out) { if (!package || !out) return E_Pointer; *out = make<TransferWatcher>(configuration().installed_chunks)->guest(); return S_Ok; }
};

template <class F> HResult factory(X64Context&, const Guid& iid, void** out) { static F* f = make<F>(); return f->QueryInterface(&iid, out); }
}  // namespace

void add_package() {
    add_runtime_class(PackageFactory::kName, &factory<PackageFactory>);
    add_runtime_class(TransferManagerFactory::kName, &factory<TransferManagerFactory>);
    add_runtime_class(TransferWatcherFactory::kName, &factory<TransferWatcherFactory>);
}
}  // namespace nue::legacy::xone::app
