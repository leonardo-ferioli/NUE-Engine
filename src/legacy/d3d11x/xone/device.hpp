// The device: ID3D11Device with the console's additions, and IDXGIDevice1 as its second interface. One per session; its references are counted but do not end it.
#pragma once
#include "xone/child.hpp"

namespace nue::d3d11x::xone {

struct IDevice;
struct IDxgiDevice;
class DeviceObject;
class ContextObject;

void unknown_interface(const char* of, const Guid& iid);        // logs it

class DeviceObject final : public abi::Interface<IDevice>, public abi::Interface<IDxgiDevice> {
public:
    using Base = abi::Interface<IDevice>;
    DeviceObject();
    void* share() { AddRef(); return static_cast<Base*>(this); }
    HResult QueryInterface(const Guid* iid, void** out);
    uint32_t AddRef() { return references_.fetch_add(1, std::memory_order_relaxed) + 1; }
    uint32_t Release() { return references_.fetch_sub(1, std::memory_order_relaxed) - 1; }

    // device_create.cpp
    HResult CreateBuffer(const BufferDescAbi* d, const SubresourceDataAbi* data, void** out);
    HResult CreateTexture1D(const Texture1DDescAbi* d, const SubresourceDataAbi* data, void** out);
    HResult CreateTexture2D(const Texture2DDescAbi* d, const SubresourceDataAbi* data, void** out);
    HResult CreateTexture3D(const Texture3DDescAbi* d, const SubresourceDataAbi* data, void** out);
    HResult CreateShaderResourceView(Resource* r, const void* d, void** out);
    HResult CreateUnorderedAccessView(Resource* r, const void* d, void** out);
    HResult CreateRenderTargetView(Resource* r, const void* d, void** out);
    HResult CreateDepthStencilView(Resource* r, const void* d, void** out);
    HResult CreateInputLayout(const InputElementAbi* e, uint32_t count, const void* code, uint64_t size, void** out);
    HResult CreateVertexShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreateHullShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreateDomainShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreateGeometryShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreatePixelShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreateComputeShader(const void* code, uint64_t size, void* linkage, void** out);
    HResult CreateBlendState(const BlendDescAbi* d, void** out);
    HResult CreateDepthStencilState(const DepthDescAbi* d, void** out);
    HResult CreateRasterizerState(const RasterDescAbi* d, void** out);
    HResult CreateSamplerState(const SamplerDescAbi* d, void** out);
    HResult CreateQuery(const QueryDescAbi* d, void** out);
    HResult CreateDeferredContext(uint32_t flags, void** out);
    // the console's
    HResult CreatePlacementBuffer(const BufferDescAbi* d, void* memory, void** out);
    HResult CreatePlacementTexture1D(const Texture1DDescAbi* d, uint32_t tile_mode, uint32_t pitch, void* memory, void** out);
    HResult CreatePlacementTexture2D(const Texture2DDescAbi* d, uint32_t tile_mode, uint32_t pitch, void* memory, void** out);
    HResult CreatePlacementTexture3D(const Texture3DDescAbi* d, uint32_t tile_mode, uint32_t pitch, void* memory, void** out);
    HResult CreateSamplerStateX(const RawSampler* d, void** out);
    HResult CreateDmaEngineContext(const void* d, void** out);

    // device.cpp
    void GetImmediateContext(void** out);
    uint32_t GetFeatureLevel() { return 0xb100; }
    uint32_t GetCreationFlags() { return 0; }
    HResult GetDeviceRemovedReason() { return abi::S_Ok; }
    uint32_t IsFencePending(uint64_t fence);
    uint32_t IsResourcePending(void* resource, uint32_t type);
    uint64_t Slot69(uint64_t) { return 0; }                                                // not known what it is for; titles call it with 0 and go on

    // IDXGIDevice1 (dxgi.cpp)
    HResult GetParent(const Guid* iid, void** out);
    HResult GetAdapter(void** out);
    HResult SetMaximumFrameLatency(uint32_t) { return abi::S_Ok; }
    HResult GetMaximumFrameLatency(uint32_t* out) { *out = 2; return abi::S_Ok; }

private:
    std::atomic<uint32_t> references_{0};
};

const uint64_t* dxgi_device_table();

}  // namespace nue::d3d11x::xone
