// The way from the device to the screen: adapter, factory, output, swap chain. The interfaces are the PC's with one method more before IDXGIObject::GetParent.
#include "xone/dxgi.hpp"
#include "xone/device.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"
#include <cmath>

namespace nue::d3d11x::xone {

struct IDxgiAdapter; struct IDxgiFactory; struct IDxgiOutput; struct IDxgiSwapChain;
static constexpr HResult kNotFound = HResult(0x887A0002);
static constexpr Guid kDxgiObject{0xaec22fb8, 0x76f3, 0x4639, {0x9b, 0xe0, 0x28, 0xeb, 0x43, 0xa6, 0x7a, 0x2e}};

// ---- output
struct GammaAbi { float scale[3], offset[3], curve[1025][3]; };
static bool plain(const GammaAbi& g) {          // the curve that changes nothing
    for (int c = 0; c < 3; ++c) {
        if (std::fabs(g.scale[c] - 1) > 1e-3f || std::fabs(g.offset[c]) > 1e-3f) return false;
        for (int i = 0; i <= 1024; ++i) if (!(std::fabs(g.curve[i][c] - float(i) / 1024) <= 2e-3f)) return false;
    }
    return true;
}
class Output final : public abi::Object<Output, abi::Interface<IDxgiOutput>> {
public:
    static constexpr Guid kIids[] = {{0xae02eedb, 0xc735, 0x4690, {0x8d, 0x52, 0x5a, 0x8d, 0xc2, 0x02, 0x13, 0xaa}}};
    Output() {
        static constexpr const char* kNames[] = {"GetDesc", "GetDisplayModeList", "FindClosestMatchingMode", "WaitForVBlank", "TakeOwnership", "ReleaseOwnership", "GetGammaControlCapabilities",
                                                 "SetGammaControl", "GetGammaControl", "SetDisplaySurface", "GetDisplaySurfaceData", "GetFrameStatistics"};
        static const uint64_t* table = [] {
            TableBuilder t("IDXGIOutput", 32, kNames, 8);
            t.set<Primary, &Output::QueryInterface>(0, "QueryInterface").set<Primary, &Output::AddRef>(1, "AddRef").set<Primary, &Output::Release>(2, "Release");
            t.set<Primary, &Output::SetGammaControl>(15, "SetGammaControl");
            return t.finish();
        }();
        vtable = table;
    }
    HResult SetGammaControl(const GammaAbi* g) {        // accepted, not applied: a title uses it for the player's brightness setting
        if (!g) return abi::E_InvalidArg;
        static std::atomic<bool> said{false};
        if (!plain(*g) && !said.exchange(true)) say("IDXGIOutput::SetGammaControl: the curve is not applied, the picture is shown without it");
        return abi::S_Ok;
    }
};

// ---- swap chain. One image: the renderer copies or shows it before present() returns, so the title can draw the next frame into it.
class SwapChain final : public abi::Object<SwapChain, abi::Interface<IDxgiSwapChain>> {
public:
    static constexpr Guid kIids[] = {{0x790a45f7, 0x0d42, 0x4876, {0x98, 0x3a, 0x0a, 0x55, 0xcf, 0xe6, 0xf4, 0xaa}}};      // IDXGISwapChain1
    SwapChain(const SwapChainDescAbi& d, Resource* image) : desc_(d), image_(image) {
        static constexpr const char* kNames[] = {"GetDevice", "Present", "GetBuffer", "SetFullscreenState", "GetFullscreenState", "GetDesc", "ResizeBuffers", "ResizeTarget", "GetContainingOutput",
                                                 "GetFrameStatistics", "GetLastPresentCount", "GetDesc1", "GetFullscreenDesc", "GetHwnd", "GetCoreWindow", "Present1"};
        static const uint64_t* table = [] {
            TableBuilder t("IDXGISwapChain1", 40, kNames, 8);
            t.set<Primary, &SwapChain::QueryInterface>(0, "QueryInterface").set<Primary, &SwapChain::AddRef>(1, "AddRef").set<Primary, &SwapChain::Release>(2, "Release");
            t.set<Primary, &SwapChain::Present>(9, "Present").set<Primary, &SwapChain::GetBuffer>(10, "GetBuffer").set<Primary, &SwapChain::GetDesc1>(19, "GetDesc1");
            return t.finish();
        }();
        vtable = table;
    }
    ~SwapChain() { image_->Release(); }
    HResult GetBuffer(uint32_t, const Guid* iid, void** out) { return image_->QueryInterface(iid, out); }
    HResult GetDesc1(SwapChainDescAbi* out) { *out = desc_; return abi::S_Ok; }
    HResult Present(uint32_t interval, uint32_t) {
        Session& s = live();
        s.pace(interval);                   // before the mutex: other threads work meanwhile
        std::lock_guard l(s.work);
        s.device.present(image_->handle(), interval);
        ++s.frames;
        return abi::S_Ok;
    }
private:
    SwapChainDescAbi desc_;
    Resource* image_;
};

HResult DXGIXPresentArray(uint32_t interval, uint32_t, uint32_t flags, uint32_t count, void* const* chains, const void*) {
    HResult result = abi::S_Ok;
    for (uint32_t i = 0; i < count; ++i)
        if (chains && chains[i]) result = static_cast<SwapChain*>(static_cast<abi::Interface<IDxgiSwapChain>*>(chains[i]))->Present(i ? 0 : interval, flags);      // one wait for all of them
    return result;
}

// ---- factory
class Factory final : public abi::Object<Factory, abi::Interface<IDxgiFactory>> {
public:
    static constexpr Guid kIids[] = {{0x50c83a1c, 0xe072, 0x4c48, {0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0}}};      // IDXGIFactory2
    static constexpr Guid kOlder[] = {kDxgiObject, {0x7b7166ec, 0x21c7, 0x44ae, {0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69}},                                  // IDXGIFactory
                                      {0x770aae78, 0xf26f, 0x4dba, {0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87}}};                                              // IDXGIFactory1
    Factory() {
        static constexpr const char* kNames[] = {"EnumAdapters", "MakeWindowAssociation", "GetWindowAssociation", "CreateSwapChain", "CreateSoftwareAdapter", "EnumAdapters1", "IsCurrent",
                                                 "IsWindowedStereoEnabled", "CreateSwapChainForHwnd", "CreateSwapChainForCoreWindow"};
        static const uint64_t* table = [] {
            TableBuilder t("IDXGIFactory2", 32, kNames, 8);
            t.set<Primary, &Factory::QueryInterface>(0, "QueryInterface").set<Primary, &Factory::AddRef>(1, "AddRef").set<Primary, &Factory::Release>(2, "Release");
            t.set<Primary, &Factory::CreateSwapChainForCoreWindow>(17, "CreateSwapChainForCoreWindow");
            return t.finish();
        }();
        vtable = table;
    }
    void* query(const Guid& iid) {
        for (const Guid& g : kOlder) if (g == iid) return guest();
        return Object::query(iid);
    }
    HResult CreateSwapChainForCoreWindow(void*, void*, const SwapChainDescAbi* d, void*, void** out) {
        if (!d || !out) return abi::E_InvalidArg;
        const Texture2DDescAbi t{d->width, d->height, 1, 1, d->format, 1, 0, 0, BindRenderTarget | BindShaderResource | (d->usage & 0x400 ? uint32_t(BindUnorderedAccess) : 0u), 0, 0, 0, 0};
        const ResourceId id = live().device.create_resource(convert(t));
        if (!id) refused("IDXGIFactory2::CreateSwapChainForCoreWindow");
        *out = (new SwapChain(*d, new Resource(Kind::Texture2D, id, t)))->guest();
        return abi::S_Ok;
    }
};
template <class T> static HResult give_as(const Guid* iid, void** out) {
    T* object = new T;
    const HResult r = object->QueryInterface(iid, out);
    object->Release();
    return r;
}

// ---- adapter
class Adapter final : public abi::Object<Adapter, abi::Interface<IDxgiAdapter>> {
public:
    static constexpr Guid kIids[] = {{0x29038f61, 0x3839, 0x4626, {0x91, 0xfd, 0x08, 0x68, 0x79, 0x01, 0x1a, 0x05}}};      // IDXGIAdapter1
    Adapter() {
        static constexpr const char* kNames[] = {"GetParent", "EnumOutputs", "GetDesc", "CheckInterfaceSupport", "GetDesc1"};
        static const uint64_t* table = [] {
            TableBuilder t("IDXGIAdapter", 24, kNames, 7);
            t.set<Primary, &Adapter::QueryInterface>(0, "QueryInterface").set<Primary, &Adapter::AddRef>(1, "AddRef").set<Primary, &Adapter::Release>(2, "Release");
            t.set<Primary, &Adapter::GetParent>(7, "GetParent").set<Primary, &Adapter::EnumOutputs>(8, "EnumOutputs");
            return t.finish();
        }();
        vtable = table;
    }
    HResult GetParent(const Guid* iid, void** out) { return give_as<Factory>(iid, out); }
    HResult EnumOutputs(uint32_t i, void** out) {
        if (!out) return abi::E_InvalidArg;
        *out = i ? nullptr : (new Output)->guest();
        return i ? kNotFound : abi::S_Ok;
    }
};
void* make_adapter() { return (new Adapter)->guest(); }

// ---- the device's second interface
HResult DeviceObject::GetParent(const Guid* iid, void** out) { return give_as<Adapter>(iid, out); }
HResult DeviceObject::GetAdapter(void** out) {
    if (!out) return abi::E_InvalidArg;
    *out = make_adapter();
    return abi::S_Ok;
}
const uint64_t* dxgi_device_table() {
    static constexpr const char* kNames[] = {"GetParent", "GetAdapter", "CreateSurface", "QueryResourceResidency", "SetGPUThreadPriority", "GetGPUThreadPriority", "SetMaximumFrameLatency",
                                             "GetMaximumFrameLatency"};
    static const uint64_t* table = [] {
        using I = abi::Interface<IDxgiDevice>;
        using D = DeviceObject;
        TableBuilder t("IDXGIDevice1", 24, kNames, 7);
        t.set<I, &D::QueryInterface>(0, "QueryInterface").set<I, &D::AddRef>(1, "AddRef").set<I, &D::Release>(2, "Release").set<I, &D::GetParent>(7, "GetParent").set<I, &D::GetAdapter>(8, "GetAdapter");
        t.set<I, &D::SetMaximumFrameLatency>(13, "SetMaximumFrameLatency").set<I, &D::GetMaximumFrameLatency>(14, "GetMaximumFrameLatency");
        return t.finish();
    }();
    return table;
}

}  // namespace nue::d3d11x::xone
