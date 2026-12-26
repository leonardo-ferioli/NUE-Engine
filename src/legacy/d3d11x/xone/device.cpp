#include "xone/device.hpp"
#include "xone/context.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

// ID3D11Device of the PC, with one method more before GetFeatureLevel, then ID3D11Device1, then the console's (from slot 59).
static constexpr const char* kNames[] = {
    "CreateBuffer", "CreateTexture1D", "CreateTexture2D", "CreateTexture3D", "CreateShaderResourceView", "CreateUnorderedAccessView", "CreateRenderTargetView", "CreateDepthStencilView",
    "CreateInputLayout", "CreateVertexShader", "CreateGeometryShader", "CreateGeometryShaderWithStreamOutput", "CreatePixelShader", "CreateHullShader", "CreateDomainShader",
    "CreateComputeShader", "CreateClassLinkage", "CreateBlendState", "CreateDepthStencilState", "CreateRasterizerState", "CreateSamplerState", "CreateQuery", "CreatePredicate",
    "CreateCounter", "CreateDeferredContext", "OpenSharedResource", "CheckFormatSupport", "CheckMultisampleQualityLevels", "CheckCounterInfo", "CheckCounter", "CheckFeatureSupport",
};
static const uint64_t* device_table() {
    static const uint64_t* table = [] {
        using I = DeviceObject::Base;
        using D = DeviceObject;
        TableBuilder t("ID3D11Device", 128, kNames, 3);
        t.set<I, &D::QueryInterface>(0, "QueryInterface").set<I, &D::AddRef>(1, "AddRef").set<I, &D::Release>(2, "Release");
        t.set<I, &D::CreateBuffer>(3, "CreateBuffer").set<I, &D::CreateTexture1D>(4, "CreateTexture1D").set<I, &D::CreateTexture2D>(5, "CreateTexture2D").set<I, &D::CreateTexture3D>(6, "CreateTexture3D");
        t.set<I, &D::CreateShaderResourceView>(7, "CreateShaderResourceView").set<I, &D::CreateUnorderedAccessView>(8, "CreateUnorderedAccessView");
        t.set<I, &D::CreateRenderTargetView>(9, "CreateRenderTargetView").set<I, &D::CreateDepthStencilView>(10, "CreateDepthStencilView").set<I, &D::CreateInputLayout>(11, "CreateInputLayout");
        t.set<I, &D::CreateVertexShader>(12, "CreateVertexShader").set<I, &D::CreateGeometryShader>(13, "CreateGeometryShader").set<I, &D::CreatePixelShader>(15, "CreatePixelShader");
        t.set<I, &D::CreateHullShader>(16, "CreateHullShader").set<I, &D::CreateDomainShader>(17, "CreateDomainShader").set<I, &D::CreateComputeShader>(18, "CreateComputeShader");
        t.set<I, &D::CreateBlendState>(20, "CreateBlendState").set<I, &D::CreateDepthStencilState>(21, "CreateDepthStencilState").set<I, &D::CreateRasterizerState>(22, "CreateRasterizerState");
        t.set<I, &D::CreateSamplerState>(23, "CreateSamplerState").set<I, &D::CreateQuery>(24, "CreateQuery").set<I, &D::CreateDeferredContext>(27, "CreateDeferredContext");
        t.set<I, &D::GetFeatureLevel>(38, "GetFeatureLevel").set<I, &D::GetCreationFlags>(39, "GetCreationFlags").set<I, &D::GetDeviceRemovedReason>(40, "GetDeviceRemovedReason");
        t.set<I, &D::GetImmediateContext>(41, "GetImmediateContext");
        t.set<I, &D::CreateDmaEngineContext>(59, "CreateDmaEngineContext").set<I, &D::IsFencePending>(60, "IsFencePending").set<I, &D::IsResourcePending>(61, "IsResourcePending");
        t.set<I, &D::CreatePlacementBuffer>(62, "CreatePlacementBuffer").set<I, &D::CreatePlacementTexture1D>(63, "CreatePlacementTexture1D");
        t.set<I, &D::CreatePlacementTexture2D>(64, "CreatePlacementTexture2D").set<I, &D::CreatePlacementTexture3D>(65, "CreatePlacementTexture3D");
        t.set<I, &D::CreateSamplerStateX>(67, "CreateSamplerStateX").set<I, &D::Slot69>(69, "slot 69");
        return t.finish();
    }();
    return table;
}

DeviceObject::DeviceObject() {
    abi::Interface<IDevice>::vtable = device_table();
    abi::Interface<IDxgiDevice>::vtable = dxgi_device_table();
}

HResult DeviceObject::QueryInterface(const Guid* iid, void** out) {
    static constexpr Guid kDevice[] = {{0xdb6f6ddb, 0xac77, 0x4e88, {0x82, 0x53, 0x81, 0x9d, 0xf9, 0xbb, 0xf1, 0x40}},      // ID3D11Device
                                       {0xa04bfb29, 0x08ef, 0x43d6, {0xa4, 0x9c, 0xa9, 0xbd, 0xbd, 0xcb, 0xe6, 0x86}},      // ID3D11Device1
                                       {0x88671610, 0x712e, 0x4f1e, {0x84, 0xab, 0x01, 0xb5, 0x94, 0x8b, 0xd3, 0x73}}};     // the console's
    static constexpr Guid kDxgi[] = {{0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}},        // IDXGIDevice
                                     {0x77db970f, 0x6276, 0x48ba, {0xba, 0x28, 0x07, 0x01, 0x43, 0xb4, 0x39, 0x2c}}};       // IDXGIDevice1
    if (!out) return abi::E_Pointer;
    *out = nullptr;
    if (*iid == abi::kIidUnknown) *out = static_cast<abi::Interface<IDevice>*>(this);
    for (const Guid& g : kDevice) if (g == *iid) *out = static_cast<abi::Interface<IDevice>*>(this);
    for (const Guid& g : kDxgi) if (g == *iid) *out = static_cast<abi::Interface<IDxgiDevice>*>(this);
    if (!*out) { unknown_interface("ID3D11Device", *iid); return abi::E_NoInterface; }
    AddRef();
    return abi::S_Ok;
}
void DeviceObject::GetImmediateContext(void** out) { *out = live().immediate->share(); }

// 0: done. Titles ask in a loop, so what is asked for has to be on its way: a fence is sent when it is inserted, and the renderer never makes the CPU wait for a
// resource whose memory it owns.
uint32_t DeviceObject::IsFencePending(uint64_t fence) { return fence && live().device.fence_pending(fence); }
uint32_t DeviceObject::IsResourcePending(void*, uint32_t) { return 0; }

}  // namespace nue::d3d11x::xone
