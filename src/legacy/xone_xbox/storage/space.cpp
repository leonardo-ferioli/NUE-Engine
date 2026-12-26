// Windows.Xbox.Storage.ConnectedStorageSpace: the saves of the profile, and the list of its containers.
#include "module.hpp"
#include "storage/container.hpp"
#include "system/user.hpp"

namespace nue::legacy::xone::xbox::storage {
namespace {
struct ISpaceStatics; struct ISpace; struct IQuery;

struct ContainerInfo { HString name; uint32_t bytes; uint32_t padding; };                      // of the title: a structure of the Windows Runtime
static_assert(sizeof(ContainerInfo) == 16);
struct ContainerInfoItem {
    using Stored = ContainerSize; using Abi = ContainerInfo;
    static Abi give(const Stored& s) { return {make_string(std::u16string_view(s.name)), uint32_t(std::min<uint64_t>(s.bytes, UINT32_MAX)), 0}; }
    static bool same(const Stored& s, Abi a) { return view(a.name) == s.name && a.bytes == s.bytes; }
};
constexpr const char* kInfoSignature = "struct(Windows.Xbox.Storage.ContainerInfo;string;u4)";

class Query final : public XboxObject<Query, Interface<IQuery>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Storage.ContainerInfoQueryResult";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit Query(std::u16string prefix) : prefix_(std::move(prefix)) { Interface<IQuery>::vtable = vtable_partial<Interface<IQuery>, 12, NUE_XONE_IINSPECTABLE(Query), Unseen{}, &Query::GetContainerInfoAsync>("IContainerInfoQueryResult"); }
    HResult GetContainerInfoAsync(void** out) {
        static const std::string signature = std::string("pinterface({bbe1fa4c-b0e3-4583-baef-1f1b2e483e56};") + kInfoSignature + ")";
        return start(async_operation(signature, "Windows.Foundation.Collections.IVectorView`1<Windows.Xbox.Storage.ContainerInfo>"), [prefix = prefix_](Store& s) -> Outcome {
            const GuestRef list = GuestRef::take(make<VectorView<ContainerInfoItem>>(collection(kInfoSignature, "Windows.Xbox.Storage.ContainerInfo"), s.list(prefix))->guest());
            return {S_Ok, [list](X64Context&, void* result) { *static_cast<void**>(result) = GuestRef(list).detach(); return S_Ok; }};
        }, out);
    }
private:
    const std::u16string prefix_;
};

class Space final : public XboxObject<Space, Interface<ISpace>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Storage.ConnectedStorageSpace";
    static constexpr Guid kIids[] = {{0xB48EEA29, 0x8323, 0x41BC, {0xBB, 0xAD, 0x2C, 0x26, 0xE2, 0x7B, 0xDA, 0x22}}};
    Space() {
        Interface<ISpace>::vtable = vtable_partial<Interface<ISpace>, 24, NUE_XONE_IINSPECTABLE(Space), Unseen{}, Unseen{}, Unseen{}, &Space::CreateContainer, &Space::DeleteContainerAsync,
                                                   &Space::CreateContainerInfoQuery, &Space::GetRemainingBytesInQuotaAsync>("IConnectedStorageSpace");
    }
    HResult CreateContainer(HString name, void** out) { return view(name).empty() ? kInvalidName : give(make<Container>(std::u16string(view(name)))->guest(), out); }    // on the disk with its first blob
    HResult DeleteContainerAsync(HString name, void** out) {
        if (view(name).empty()) return kInvalidName;
        return start(async_action(), [n = std::u16string(view(name))](Store& s) { return Outcome{code_of(s.remove(n)), {}}; }, out);
    }
    HResult CreateContainerInfoQuery(HString prefix, void** out) { return give(make<Query>(std::u16string(view(prefix)))->guest(), out); }
    HResult GetRemainingBytesInQuotaAsync(void** out) {
        return start(async_operation("i4"), [](Store& s) -> Outcome {
            const int32_t left = int32_t(std::min<uint64_t>(s.room(), INT32_MAX));
            return {S_Ok, [left](X64Context&, void* result) { *static_cast<int32_t*>(result) = left; return S_Ok; }};
        }, out);
    }
private:
    static constexpr HResult kInvalidName = int32_t(0x80830001);
};

class Spaces final : public XboxObject<Spaces, Interface<ISpaceStatics>> {
public:
    static constexpr const char* kName = Space::kName;
    static constexpr Guid kIids[] = {{0x07020414, 0xB3E9, 0x47C8, {0xA3, 0x6F, 0xF2, 0x4E, 0x2D, 0xC6, 0x55, 0x73}}};
    Spaces() { Interface<ISpaceStatics>::vtable = vtable_partial<Interface<ISpaceStatics>, 16, NUE_XONE_IINSPECTABLE(Spaces), &Spaces::GetForUserAsync>("IConnectedStorageSpaceStatics"); }
    HResult GetForUserAsync(void* user, void** out) {
        if (!user) return E_InvalidArg;                                                         // there is one profile: any user the title has is it
        return start(async_operation("rc(Windows.Xbox.Storage.ConnectedStorageSpace;{b48eea29-8323-41bc-bbad-2c26e27bda22})", kName), [](Store&) -> Outcome {
            static Space* space = make<Space>();
            return {S_Ok, [](X64Context&, void* result) { *static_cast<void**>(result) = GuestRef::share(space->guest()).detach(); return S_Ok; }};
        }, out);
    }
};
}  // namespace

void add_connected_storage() { add_class<Spaces>(); }

}  // namespace nue::legacy::xone::xbox::storage
