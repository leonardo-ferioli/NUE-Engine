// The objects a device gives the title: resources, views, states, shaders, queries, lists. Each stands for one handle of the layer.
//
// An object lives while the title has references or a context has it bound ("pins"), as in Direct3D 11: only the first are what AddRef and Release answer.
#pragma once
#include "nue_legacy/xone/com.hpp"
#include "xone/abi.hpp"
#include <atomic>

namespace nue::d3d11x::xone {

struct IChild;                      // tag of ID3D11DeviceChild and everything derived from it

enum class Kind : uint8_t {
    Buffer, Texture1D, Texture2D, Texture3D, ShaderResourceView, UnorderedAccessView, RenderTargetView, DepthStencilView, Sampler, Blend, Depth, Raster, InputLayout,
    VertexShader, HullShader, DomainShader, GeometryShader, PixelShader, ComputeShader, Query, CommandList, Count
};

class Child : public abi::Interface<IChild> {
public:
    HResult QueryInterface(const Guid* iid, void** out);
    uint32_t AddRef() { return uint32_t(counts_.fetch_add(1, std::memory_order_relaxed) + 1); }
    uint32_t Release();
    void GetDevice(void** out);
    HResult GetPrivateData(const Guid*, uint32_t* size, void* data);
    HResult SetPrivateData(const Guid*, uint32_t size, const void* data);
    HResult SetPrivateDataInterface(const Guid*, void* object);

    void pin() { counts_.fetch_add(kPin, std::memory_order_relaxed); }
    void unpin();
    Kind kind() const { return kind_; }
    uint32_t id() const { return id_; }     // 0: the creation failed while probing

    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

protected:
    Child(Kind kind, uint32_t id);
    ~Child() = default;

private:
    static constexpr uint64_t kPin = uint64_t(1) << 32;
    void drop(uint64_t before, uint64_t taken);

    std::atomic<uint64_t> counts_{1};
    // Headers of the console copy the GPU's description of an object from here (+0x20, +0x30) into the command buffer on their fast path. This layer never lets them
    // take it (ContextObject), but what they read must exist.
    [[maybe_unused]] uint8_t gpu_description_[0x60] = {};
    uint32_t id_;
    Kind kind_;
};

class Resource final : public Child {       // the four kinds; `text` is the description as the title gave it
public:
    template <class D> Resource(Kind kind, ResourceId id, const D& d) : Child(kind, id.id), size_(sizeof d) { std::memcpy(abi_, &d, sizeof d); }
    void GetType(uint32_t* out);
    void SetEvictionPriority(uint32_t v) { priority_ = v; }
    uint32_t GetEvictionPriority() { return priority_; }
    void GetDesc(void* out);
    ResourceId handle() const { return {id()}; }
private:
    uint8_t abi_[sizeof(Texture2DDescAbi)];
    uint32_t size_, priority_ = 0;
};
class View final : public Child {           // the four kinds
public:
    View(Kind kind, ViewId id, Resource* resource, const ViewDescAbi& d) : Child(kind, id.id), resource_(resource), desc_(d) { resource->pin(); }
    ~View() { resource_->unpin(); }
    void GetResource(void** out);
    void GetDesc(void* out);
    Resource* resource() const { return resource_; }
    ViewId handle() const { return {id()}; }
private:
    Resource* resource_;
    ViewDescAbi desc_;                      // or a DepthViewDescAbi: the same size
};
class Sampler final : public Child {
public:
    Sampler(SamplerId id, const SamplerDescAbi& d, const RawSampler& raw) : Child(Kind::Sampler, id.id), desc_(d), raw_(raw) {}
    void GetDesc(SamplerDescAbi* out) { *out = desc_; }
    void GetRaw(RawSampler* out) { *out = raw_; }
    SamplerId handle() const { return {id()}; }
private:
    SamplerDescAbi desc_;
    RawSampler raw_;
};
template <class D, Kind K, class Id> class State final : public Child {
public:
    State(Id id, const D& d) : Child(K, id.id), desc_(d) {}
    void GetDesc(D* out) { *out = desc_; }
    Id handle() const { return {id()}; }
private:
    D desc_;
};
using BlendState = State<BlendDescAbi, Kind::Blend, BlendId>;
using DepthState = State<DepthDescAbi, Kind::Depth, DepthId>;
using RasterState = State<RasterDescAbi, Kind::Raster, RasterId>;
class Shader final : public Child {         // the six kinds
public:
    Shader(Kind kind, ShaderId id) : Child(kind, id.id) {}
    ShaderId handle() const { return {id()}; }
};
class InputLayout final : public Child {
public:
    explicit InputLayout(LayoutId id) : Child(Kind::InputLayout, id.id) {}
    LayoutId handle() const { return {id()}; }
};
class Query final : public Child {
public:
    Query(QueryId id, const QueryDescAbi& d) : Child(Kind::Query, id.id), desc_(d) {}
    uint32_t GetDataSize();
    void GetDesc(QueryDescAbi* out) { *out = desc_; }
    QueryId handle() const { return {id()}; }
private:
    QueryDescAbi desc_;
};
class CommandList final : public Child {
public:
    explicit CommandList(ListId id) : Child(Kind::CommandList, id.id) {}
    uint32_t GetContextFlags() { return 0; }
    ListId handle() const { return {id()}; }
};

constexpr size_t view_desc_size(Kind k) { return k == Kind::RenderTargetView || k == Kind::UnorderedAccessView ? 20 : 24; }

// The handle of what the title passed; null gives an empty handle.
template <class T> inline auto handle(T* object) { return object ? object->handle() : decltype(object->handle()){}; }

// A bound object.
template <class T> class Pin {
public:
    Pin() = default;
    ~Pin() { if (p_) p_->unpin(); }
    Pin(const Pin&) = delete;
    Pin& operator=(const Pin&) = delete;
    void set(T* p) { if (p == p_) return; if (p) p->pin(); if (T* old = std::exchange(p_, p)) old->unpin(); }
    T* get() const { return p_; }
    T* share() const { if (p_) p_->AddRef(); return p_; }     // for the Get functions
private:
    T* p_ = nullptr;
};

}  // namespace nue::d3d11x::xone
