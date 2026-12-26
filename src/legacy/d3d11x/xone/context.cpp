#include "xone/context.hpp"
#include "xone/device.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

// The same functions fill the table inside the object and the ordinary one.
static const uint64_t* context_table() {
    static const uint64_t* table = [] {
        using I = ContextObject::Base;
        using C = ContextObject;
        TableBuilder t("ID3D11DeviceContextX", 256, kContextMethods, 8);
        t.set<I, &C::QueryInterface>(0, "QueryInterface").set<I, &C::AddRef>(1, "AddRef").set<I, &C::Release>(2, "Release").set<I, &C::GetDevice>(3, "GetDevice");

        t.set<I, &C::SetConstantBuffers<Stage::Vertex>>(8, "VSSetConstantBuffers").set<I, &C::SetShaderResources<Stage::Pixel>>(9, "PSSetShaderResources");
        t.set<I, &C::SetShader<Stage::Pixel>>(10, "PSSetShader").set<I, &C::SetSamplers<Stage::Pixel>>(11, "PSSetSamplers").set<I, &C::SetShader<Stage::Vertex>>(12, "VSSetShader");
        t.set<I, &C::DrawIndexed>(13, "DrawIndexed").set<I, &C::Draw>(14, "Draw").set<I, &C::Map>(15, "Map").set<I, &C::Unmap>(16, "Unmap");
        t.set<I, &C::SetConstantBuffers<Stage::Pixel>>(17, "PSSetConstantBuffers").set<I, &C::IASetInputLayout>(18, "IASetInputLayout").set<I, &C::IASetVertexBuffers>(19, "IASetVertexBuffers");
        t.set<I, &C::IASetIndexBuffer>(20, "IASetIndexBuffer").set<I, &C::DrawIndexedInstanced>(21, "DrawIndexedInstanced").set<I, &C::DrawInstanced>(22, "DrawInstanced");
        t.set<I, &C::SetConstantBuffers<Stage::Geometry>>(23, "GSSetConstantBuffers").set<I, &C::SetShader<Stage::Geometry>>(24, "GSSetShader");
        t.set<I, &C::SetShaderResources<Stage::Vertex>>(25, "VSSetShaderResources").set<I, &C::SetSamplers<Stage::Vertex>>(26, "VSSetSamplers");
        t.set<I, &C::Begin>(27, "Begin").set<I, &C::End>(28, "End").set<I, &C::GetData>(29, "GetData");
        t.set<I, &C::SetShaderResources<Stage::Geometry>>(31, "GSSetShaderResources").set<I, &C::SetSamplers<Stage::Geometry>>(32, "GSSetSamplers");
        t.set<I, &C::OMSetRenderTargets>(33, "OMSetRenderTargets").set<I, &C::OMSetRenderTargetsAndUnorderedAccessViews>(34, "OMSetRenderTargetsAndUnorderedAccessViews");
        t.set<I, &C::OMSetBlendState>(35, "OMSetBlendState").set<I, &C::OMSetDepthStencilState>(36, "OMSetDepthStencilState");
        t.set<I, &C::DrawIndexedInstancedIndirect>(39, "DrawIndexedInstancedIndirect").set<I, &C::DrawInstancedIndirect>(40, "DrawInstancedIndirect");
        t.set<I, &C::Dispatch>(41, "Dispatch").set<I, &C::DispatchIndirect>(42, "DispatchIndirect").set<I, &C::RSSetState>(43, "RSSetState");
        t.set<I, &C::RSSetViewports>(44, "RSSetViewports").set<I, &C::RSSetScissorRects>(45, "RSSetScissorRects");
        t.set<I, &C::CopySubresourceRegion>(46, "CopySubresourceRegion").set<I, &C::CopyResource>(47, "CopyResource").set<I, &C::UpdateSubresource>(48, "UpdateSubresource");
        t.set<I, &C::CopyStructureCount>(49, "CopyStructureCount").set<I, &C::ClearRenderTargetView>(50, "ClearRenderTargetView");
        t.set<I, &C::ClearUnorderedAccessViewUint>(51, "ClearUnorderedAccessViewUint").set<I, &C::ClearUnorderedAccessViewFloat>(52, "ClearUnorderedAccessViewFloat");
        t.set<I, &C::ClearDepthStencilView>(53, "ClearDepthStencilView").set<I, &C::GenerateMips>(54, "GenerateMips").set<I, &C::ResolveSubresource>(57, "ResolveSubresource");
        t.set<I, &C::ExecuteCommandList>(58, "ExecuteCommandList");
        t.set<I, &C::SetShaderResources<Stage::Hull>>(59, "HSSetShaderResources").set<I, &C::SetShader<Stage::Hull>>(60, "HSSetShader");
        t.set<I, &C::SetSamplers<Stage::Hull>>(61, "HSSetSamplers").set<I, &C::SetConstantBuffers<Stage::Hull>>(62, "HSSetConstantBuffers");
        t.set<I, &C::SetShaderResources<Stage::Domain>>(63, "DSSetShaderResources").set<I, &C::SetShader<Stage::Domain>>(64, "DSSetShader");
        t.set<I, &C::SetSamplers<Stage::Domain>>(65, "DSSetSamplers").set<I, &C::SetConstantBuffers<Stage::Domain>>(66, "DSSetConstantBuffers");
        t.set<I, &C::SetShaderResources<Stage::Compute>>(67, "CSSetShaderResources").set<I, &C::CSSetUnorderedAccessViews>(68, "CSSetUnorderedAccessViews");
        t.set<I, &C::SetShader<Stage::Compute>>(69, "CSSetShader").set<I, &C::SetSamplers<Stage::Compute>>(70, "CSSetSamplers").set<I, &C::SetConstantBuffers<Stage::Compute>>(71, "CSSetConstantBuffers");
        t.set<I, &C::PSGetShaderResources>(73, "PSGetShaderResources").set<I, &C::GetShader<Stage::Pixel>>(74, "PSGetShader").set<I, &C::PSGetSamplers>(75, "PSGetSamplers");
        t.set<I, &C::GetShader<Stage::Vertex>>(76, "VSGetShader").set<I, &C::GetShader<Stage::Geometry>>(82, "GSGetShader").set<I, &C::OMGetRenderTargets>(89, "OMGetRenderTargets");
        t.set<I, &C::OMGetBlendState>(91, "OMGetBlendState").set<I, &C::OMGetDepthStencilState>(92, "OMGetDepthStencilState").set<I, &C::RSGetState>(94, "RSGetState");
        t.set<I, &C::RSGetViewports>(95, "RSGetViewports").set<I, &C::RSGetScissorRects>(96, "RSGetScissorRects");
        t.set<I, &C::GetShader<Stage::Hull>>(98, "HSGetShader").set<I, &C::GetShader<Stage::Domain>>(102, "DSGetShader").set<I, &C::GetShader<Stage::Compute>>(107, "CSGetShader");
        t.set<I, &C::ClearState>(110, "ClearState").set<I, &C::Flush>(111, "Flush").set<I, &C::GetType>(112, "GetType").set<I, &C::GetContextFlags>(113, "GetContextFlags");
        t.set<I, &C::FinishCommandList>(114, "FinishCommandList");
        t.set<I, &C::SetConstantBuffers1<Stage::Vertex>>(119, "VSSetConstantBuffers1").set<I, &C::SetConstantBuffers1<Stage::Hull>>(120, "HSSetConstantBuffers1");
        t.set<I, &C::SetConstantBuffers1<Stage::Domain>>(121, "DSSetConstantBuffers1").set<I, &C::SetConstantBuffers1<Stage::Geometry>>(122, "GSSetConstantBuffers1");
        t.set<I, &C::SetConstantBuffers1<Stage::Pixel>>(123, "PSSetConstantBuffers1").set<I, &C::SetConstantBuffers1<Stage::Compute>>(124, "CSSetConstantBuffers1");

        // The console's own. The names are ours, from what titles do with them.
        t.set<I, &C::FlushGpuCaches>(151, "FlushGpuCaches").set<I, &C::FlushGpuCacheRange>(152, "FlushGpuCacheRange").set<I, &C::Note<Hint::WaitUntilIdle>>(153, "InsertWaitUntilIdle");
        t.set<I, &C::InsertFence>(154, "InsertFence").set<I, &C::Note<Hint::WaitUntilIdle>>(155, "InsertWaitOnFence");      // one queue: what comes later waits anyway
        t.set<I, &C::Inherit<BindingClass::ConstantBuffer>>(156, "InheritConstantBuffer").set<I, &C::Inherit<BindingClass::ShaderResource>>(157, "InheritShaderResource");
        t.set<I, &C::Note<Hint::AutomaticFlush>>(196, "SetAutomaticFlush").set<I, &C::Note<Hint::WriteEvent>>(197, "WriteEvent");
        t.set<I, &C::Note<Hint::Suspend>>(198, "Suspend").set<I, &C::Note<Hint::Resume>>(199, "Resume");
        t.set<I, &C::CommandRoom>(208, "CommandRoom").set<I, &C::SetFastResources>(209, "SetFastResources").set<I, &C::WriteAtEndOfPipe>(214, "WriteAtEndOfPipe");
        t.set<I, &C::Note<Hint::Unknown>>(222, "slot 222, after OMSetRenderTargets").set<I, &C::Note<Hint::Unknown>>(223, "slot 223, memory and a number");
        t.set<I, &C::Note<Hint::Unknown>>(240, "slot 240, a resource");
        return t.finish();
    }();
    return table;
}

static constexpr size_t kRoom = 4096;

ContextObject::ContextObject(Context* to) : to_(to), room_(new uint8_t[kRoom]) {
    const uint8_t* start = reinterpret_cast<const uint8_t*>(this);
    if (header_ - start != 0x10 || reinterpret_cast<const uint8_t*>(methods_) - start != kMethods) abi::fatal("legacy_d3d11x: the compiler moved the fields of ContextObject");
    vtable = context_table();
    std::memcpy(methods_, vtable, sizeof methods_);
    at<uint8_t>(0x390) = 3;
    CommandRoom();
}
ContextObject::ContextObject(Context& immediate) : ContextObject(&immediate) {}
ContextObject::ContextObject(std::unique_ptr<Recorder> deferred) : ContextObject(deferred.get()) { recorder_ = std::move(deferred); }
ContextObject::~ContextObject() = default;

std::unique_lock<std::mutex> ContextObject::work() { return recorder_ ? std::unique_lock<std::mutex>() : std::unique_lock<std::mutex>(live().work); }

HResult ContextObject::QueryInterface(const Guid* iid, void** out) {
    static constexpr Guid kKnown[] = {{0x1841e5c8, 0x16b0, 0x489b, {0xbc, 0xc8, 0x44, 0xcf, 0xb0, 0xd5, 0xde, 0xae}},       // ID3D11DeviceChild
                                      {0xc0bfa96c, 0xe089, 0x44fb, {0x8e, 0xaf, 0x26, 0xf8, 0x79, 0x61, 0x90, 0xda}},       // ID3D11DeviceContext
                                      {0xbb2c6faa, 0xb5fb, 0x4082, {0x8e, 0x6b, 0x38, 0x8b, 0x8c, 0xfa, 0x90, 0xe1}},       // ID3D11DeviceContext1
                                      {0x9458fe06, 0xc78d, 0x47f7, {0x96, 0xa0, 0xec, 0x7b, 0x72, 0x7b, 0xe1, 0xe9}},       // the console's
                                      {0x48800095, 0x7134, 0x4be7, {0x91, 0x86, 0xb8, 0x6b, 0xec, 0xb2, 0x64, 0x77}}};
    if (!out) return abi::E_Pointer;
    *out = nullptr;
    bool known = *iid == abi::kIidUnknown;
    for (const Guid& g : kKnown) known |= g == *iid;
    if (!known) { unknown_interface("ID3D11DeviceContext", *iid); return abi::E_NoInterface; }
    *out = share();
    return abi::S_Ok;
}
uint32_t ContextObject::Release() {
    const uint32_t left = references_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (!left && recorder_) delete this;            // the immediate one lives as long as the session
    return left;
}
void ContextObject::GetDevice(void** out) { *out = live().device_object->share(); }

}  // namespace nue::d3d11x::xone
