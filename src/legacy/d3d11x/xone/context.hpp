// A device context as titles compiled for the console see it: the functions are in a table inside the object (slot n at +0x3d0 + 8n), some state is written straight
// into it by code from the headers, and QueryInterface gives the same pointer for every version of the interface.
//
//   +0x000  table of IUnknown and ID3D11DeviceChild      +0x174  primitive type << 9, written by IASetPrimitiveTopology
//   +0x050  command buffer: position, +0x058 its end     +0x390  bits: 1 = "the fast path of the headers may not write commands itself"
//   +0x3d0  the functions
//
// The immediate context works under the session's mutex, because DMA contexts and fences of other threads use the same renderer. Deferred contexts only record.
#pragma once
#include "nue_legacy/d3d11x/command_stream.hpp"
#include "xone/child.hpp"
#include <memory>
#include <mutex>

namespace nue::d3d11x::xone {

struct IContext;

class ContextObject final : public abi::Interface<IContext> {
public:
    using Base = abi::Interface<IContext>;
    explicit ContextObject(Context& immediate);
    explicit ContextObject(std::unique_ptr<Recorder> deferred);
    ~ContextObject();
    void* share() { AddRef(); return guest(); }

    HResult QueryInterface(const Guid* iid, void** out);
    uint32_t AddRef() { return references_.fetch_add(1, std::memory_order_relaxed) + 1; }
    uint32_t Release();
    void GetDevice(void** out);

    // ---- context_state.cpp
    template <Stage S> void SetShader(Shader* s, void*, uint32_t) { set_shader(S, s); }
    template <Stage S> void SetConstantBuffers(uint32_t first, uint32_t n, Resource* const* b) { set_constants(S, first, n, b, nullptr, nullptr); }
    template <Stage S> void SetConstantBuffers1(uint32_t first, uint32_t n, Resource* const* b, const uint32_t* from, const uint32_t* count) { set_constants(S, first, n, b, from, count); }
    template <Stage S> void SetShaderResources(uint32_t first, uint32_t n, View* const* v) { set_resources(S, first, n, v); }
    template <Stage S> void SetSamplers(uint32_t first, uint32_t n, Sampler* const* s) { set_samplers(S, first, n, s); }
    void CSSetUnorderedAccessViews(uint32_t first, uint32_t n, View* const* v, const uint32_t* counters);
    void IASetInputLayout(InputLayout* l) { to_->set_input_layout(handle(l)); }
    void IASetVertexBuffers(uint32_t first, uint32_t n, Resource* const* b, const uint32_t* strides, const uint32_t* offsets);
    void IASetIndexBuffer(uint32_t size, Resource* b, uint32_t offset) { to_->set_index_buffer(handle(b), size ? IndexSize::Bits32 : IndexSize::Bits16, offset); }
    void OMSetRenderTargets(uint32_t n, View* const* targets, View* depth);
    void OMSetRenderTargetsAndUnorderedAccessViews(uint32_t n, View* const* targets, View* depth, uint32_t first, uint32_t views, View* const* v, const uint32_t* counters);
    void OMSetBlendState(BlendState* s, const float* factor, uint32_t mask);
    void OMSetDepthStencilState(DepthState* s, uint32_t reference);
    void RSSetState(RasterState* s);
    void RSSetViewports(uint32_t n, const Viewport* v);
    void RSSetScissorRects(uint32_t n, const Rect* r);
    void ClearState();
    void SetFastResources(const uint8_t* begin, const uint8_t* end);
    template <BindingClass B> void Inherit(uint32_t stage, uint32_t slot, uint32_t from_stage, uint32_t from_slot) { inherit(B, stage, slot, from_stage, from_slot); }

    // ---- context_get.cpp
    void PSGetShaderResources(uint32_t first, uint32_t n, void** out);
    void PSGetSamplers(uint32_t first, uint32_t n, void** out);
    template <Stage S> void GetShader(void** out, void**, uint32_t* count) { get_shader(S, out, count); }
    void OMGetRenderTargets(uint32_t n, void** targets, void** depth);
    void OMGetBlendState(void** s, float* factor, uint32_t* mask);
    void OMGetDepthStencilState(void** s, uint32_t* reference);
    void RSGetState(void** s) { *s = raster_.share(); }
    void RSGetViewports(uint32_t* n, Viewport* out);
    void RSGetScissorRects(uint32_t* n, Rect* out);
    uint32_t GetType() { return recorder_ ? 1 : 0; }
    uint32_t GetContextFlags() { return 0; }

    // ---- context_work.cpp
    void DrawIndexed(uint64_t count_and_first, int32_t base);
    void Draw(uint32_t count, uint32_t first);
    void DrawIndexedInstanced(uint64_t count_and_first, uint64_t instance_and_base, uint32_t instances);
    void DrawInstanced(uint32_t count, uint64_t instance_and_first, uint32_t instances);
    void DrawIndexedInstancedIndirect(Resource* args, uint32_t offset);
    void DrawInstancedIndirect(Resource* args, uint32_t offset);
    void Dispatch(uint32_t x, uint32_t y, uint32_t z);
    void DispatchIndirect(Resource* args, uint32_t offset);
    void ClearRenderTargetView(View* v, const float* color);
    void ClearUnorderedAccessViewUint(View* v, const uint32_t* value);
    void ClearUnorderedAccessViewFloat(View* v, const uint32_t* bits);
    void ClearDepthStencilView(View* v, uint32_t flags, float depth, uint32_t stencil);
    HResult Map(Resource* r, uint32_t subresource, uint32_t type, uint32_t flags, MappedAbi* out);
    void Unmap(Resource* r, uint32_t subresource);
    void CopySubresourceRegion(Resource* d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, Resource* s, uint32_t ss, const Box* box);
    void CopyResource(Resource* d, Resource* s);
    void UpdateSubresource(Resource* r, uint32_t subresource, const Box* box, const std::byte* data, uint32_t row_pitch, uint32_t slice_pitch);
    void CopyStructureCount(Resource* d, uint32_t offset, View* s);
    void GenerateMips(View* v);
    void ResolveSubresource(Resource* d, uint32_t ds, Resource* s, uint32_t ss, uint32_t format);
    void ExecuteCommandList(CommandList* l, uint32_t restore);
    HResult FinishCommandList(uint32_t restore, void** out);
    void Flush();

    // ---- context_sync.cpp
    void Begin(Query* q);
    void End(Query* q);
    HResult GetData(Query* q, void* data, uint32_t size, uint32_t flags);
    void FlushGpuCaches(Resource* r);
    void FlushGpuCacheRange(uint32_t flags, void* memory, uint64_t bytes);
    uint64_t InsertFence(uint32_t flags);
    template <Hint H> void Note(uint64_t argument) { to_->hint(H, argument); }          // caches, idling, events: the renderer sees to these itself
    void* CommandRoom();
    void WriteAtEndOfPipe(void* where, uint32_t value);

private:
    explicit ContextObject(Context* to);
    std::unique_lock<std::mutex> work();                                                // held while the renderer works; empty for a deferred context
    void topology();                                                                    // what the headers wrote, before each draw
    void forget();                                                                      // the mirror goes back to the default state

    void set_shader(Stage s, Shader* shader);
    void set_constants(Stage s, uint32_t first, uint32_t n, Resource* const* b, const uint32_t* from, const uint32_t* count);
    void set_resources(Stage s, uint32_t first, uint32_t n, View* const* v);
    void set_samplers(Stage s, uint32_t first, uint32_t n, Sampler* const* v);
    void inherit(BindingClass what, uint32_t stage, uint32_t slot, uint32_t from_stage, uint32_t from_slot);
    void get_shader(Stage s, void** out, uint32_t* count);

    static constexpr size_t kMethods = 0x3d0, kSlots = 256;
    std::atomic<uint32_t> references_{1};                                               // +0x008
    alignas(16) uint8_t header_[kMethods - 0x10] = {};                                  // +0x010
    uint64_t methods_[kSlots];                                                          // +0x3d0
    template <class T> T& at(size_t offset) { return *reinterpret_cast<T*>(header_ + offset - 0x10); }

    Context* to_;
    std::unique_ptr<Recorder> recorder_;
    uint32_t topology_ = 0;                                                             // the last one sent
    std::unique_ptr<uint8_t[]> room_;

    // What the Get functions answer; the layer keeps the rest itself.
    std::array<Pin<Shader>, kStages> shaders_;
    std::array<Pin<View>, kResources> pixel_resources_;
    std::array<Pin<Sampler>, kSamplers> pixel_samplers_;
    std::array<Pin<View>, kTargets> targets_;
    Pin<View> depth_view_;
    Pin<BlendState> blend_;
    Pin<DepthState> depth_;
    Pin<RasterState> raster_;
    std::array<float, 4> blend_factor_{1, 1, 1, 1};
    uint32_t sample_mask_ = 0xffffffff, stencil_reference_ = 0, viewport_count_ = 0, scissor_count_ = 0;
    std::array<Viewport, kViewports> viewports_{};
    std::array<Rect, kViewports> scissors_{};
    bool pixel_storage_ = false;                                                        // unordered access views next to the targets
};

}  // namespace nue::d3d11x::xone
