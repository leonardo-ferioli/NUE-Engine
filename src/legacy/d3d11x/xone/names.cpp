#include "xone/names.hpp"
#include "xone/session.hpp"
#include <deque>
#include <mutex>
#include <set>

namespace nue::d3d11x::xone {

static std::mutex g_mutex;

const char* keep(std::string text) {
    static std::deque<std::string> texts;
    std::lock_guard lock(g_mutex);
    return texts.emplace_back(std::move(text)).c_str();
}

void not_done(const char* what) {
    if (!session() || !session()->host.probe) abi::fatal("legacy_d3d11x: %s is not written", what);
    static std::set<std::string> said;
    {
        std::lock_guard lock(g_mutex);
        if (!said.insert(what).second) return;
    }
    say(std::string("missing: ") + what);
}
static void missing_method(X64Context& c) {
    not_done(abi::bridge::name_of(c.r[abi::R11]));
    c.r[abi::RAX] = 0;
    abi::return_to_guest(c);
}
uint64_t missing(const char* name) { return abi::bridge::add_host(&missing_method, name); }

TableBuilder::TableBuilder(std::string name, uint32_t slots, std::span<const char* const> methods, uint32_t first) : interface_(std::move(name)), slots_(slots) {
    for (uint32_t i = 0; i < slots; ++i) {
        const bool known = i >= first && i - first < methods.size();
        slots_[i] = missing(keep(interface_ + "::" + (known ? methods[i - first] : "method") + " (slot " + std::to_string(i) + ")"));
    }
}
TableBuilder& TableBuilder::put(uint32_t slot, const char* name, X64Function* f) {
    slots_.at(slot) = abi::bridge::add_host(f, keep(interface_ + "::" + name));
    return *this;
}
const uint64_t* TableBuilder::finish() {
    uint64_t* t = new uint64_t[slots_.size()];
    std::copy(slots_.begin(), slots_.end(), t);
    return t;
}

// The console's list is the PC's (d3d11.h, d3d11_1.h) with one method more before it and without IASetPrimitiveTopology, which its headers do inline: from slot 25
// the numbers are the same.
static constexpr const char* kNames[] = {
    "VSSetConstantBuffers", "PSSetShaderResources", "PSSetShader", "PSSetSamplers", "VSSetShader", "DrawIndexed", "Draw", "Map", "Unmap", "PSSetConstantBuffers", "IASetInputLayout",
    "IASetVertexBuffers", "IASetIndexBuffer", "DrawIndexedInstanced", "DrawInstanced", "GSSetConstantBuffers", "GSSetShader", "VSSetShaderResources", "VSSetSamplers", "Begin", "End",
    "GetData", "SetPredication", "GSSetShaderResources", "GSSetSamplers", "OMSetRenderTargets", "OMSetRenderTargetsAndUnorderedAccessViews", "OMSetBlendState", "OMSetDepthStencilState",
    "SOSetTargets", "DrawAuto", "DrawIndexedInstancedIndirect", "DrawInstancedIndirect", "Dispatch", "DispatchIndirect", "RSSetState", "RSSetViewports", "RSSetScissorRects",
    "CopySubresourceRegion", "CopyResource", "UpdateSubresource", "CopyStructureCount", "ClearRenderTargetView", "ClearUnorderedAccessViewUint", "ClearUnorderedAccessViewFloat",
    "ClearDepthStencilView", "GenerateMips", "SetResourceMinLOD", "GetResourceMinLOD", "ResolveSubresource", "ExecuteCommandList", "HSSetShaderResources", "HSSetShader", "HSSetSamplers",
    "HSSetConstantBuffers", "DSSetShaderResources", "DSSetShader", "DSSetSamplers", "DSSetConstantBuffers", "CSSetShaderResources", "CSSetUnorderedAccessViews", "CSSetShader",
    "CSSetSamplers", "CSSetConstantBuffers", "VSGetConstantBuffers", "PSGetShaderResources", "PSGetShader", "PSGetSamplers", "VSGetShader", "PSGetConstantBuffers", "IAGetInputLayout",
    "IAGetVertexBuffers", "IAGetIndexBuffer", "GSGetConstantBuffers", "GSGetShader", "IAGetPrimitiveTopology", "VSGetShaderResources", "VSGetSamplers", "GetPredication",
    "GSGetShaderResources", "GSGetSamplers", "OMGetRenderTargets", "OMGetRenderTargetsAndUnorderedAccessViews", "OMGetBlendState", "OMGetDepthStencilState", "SOGetTargets", "RSGetState",
    "RSGetViewports", "RSGetScissorRects", "HSGetShaderResources", "HSGetShader", "HSGetSamplers", "HSGetConstantBuffers", "DSGetShaderResources", "DSGetShader", "DSGetSamplers",
    "DSGetConstantBuffers", "CSGetShaderResources", "CSGetUnorderedAccessViews", "CSGetShader", "CSGetSamplers", "CSGetConstantBuffers", "ClearState", "Flush", "GetType",
    "GetContextFlags", "FinishCommandList", "CopySubresourceRegion1", "UpdateSubresource1", "DiscardResource", "DiscardView", "VSSetConstantBuffers1", "HSSetConstantBuffers1",
    "DSSetConstantBuffers1", "GSSetConstantBuffers1", "PSSetConstantBuffers1", "CSSetConstantBuffers1", "VSGetConstantBuffers1", "HSGetConstantBuffers1", "DSGetConstantBuffers1",
    "GSGetConstantBuffers1", "PSGetConstantBuffers1", "CSGetConstantBuffers1", "SwapDeviceContextState", "ClearView", "DiscardView1",
};
const std::span<const char* const> kContextMethods{kNames};

}  // namespace nue::d3d11x::xone
