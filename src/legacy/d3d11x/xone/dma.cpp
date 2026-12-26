#include "xone/dma.hpp"
#include "xone/child.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

struct IDma;

// There is one queue here, so the order in which the title calls is the order of the work, and waiting for a fence of another queue needs nothing.
class DmaContext final : public abi::Object<DmaContext, abi::Interface<IDma>> {
public:
    static constexpr Guid kIids[] = {{0x1841e5c8, 0x16b0, 0x489b, {0xbc, 0xc8, 0x44, 0xcf, 0xb0, 0xd5, 0xde, 0xae}}};       // ID3D11DeviceChild
    DmaContext();
    void CopyResource(Resource* d, Resource* s, uint32_t) { std::lock_guard l(live().work); live().device.immediate().copy_resource(handle(d), handle(s)); }
    uint64_t InsertFence(uint32_t) { std::lock_guard l(live().work); return live().device.insert_fence(); }
    void InsertWaitOnFence(uint32_t, uint64_t) {}
    void Submit() { std::lock_guard l(live().work); live().device.immediate().flush(); }
    void GetLastError(uint32_t* out) { if (out) *out = 0; }
    void FillMemoryWithValue(std::byte* memory, uint64_t bytes, uint32_t value);
    // The engines undo LZ compression too. A title has to be ready for a refusal, and then does it itself.
    HResult LzDecompress(void*, const void*, uint32_t, uint32_t) { return abi::E_Fail; }
};

DmaContext::DmaContext() {
    static const uint64_t* table = [] {
        using I = Primary;
        using D = DmaContext;
        TableBuilder t("ID3D11DmaEngineContextX", 48);
        t.set<I, &D::QueryInterface>(0, "QueryInterface").set<I, &D::AddRef>(1, "AddRef").set<I, &D::Release>(2, "Release");
        t.set<I, &D::CopyResource>(9, "CopyResource").set<I, &D::InsertFence>(16, "InsertFence").set<I, &D::InsertWaitOnFence>(17, "InsertWaitOnFence").set<I, &D::Submit>(18, "Submit");
        t.set<I, &D::GetLastError>(19, "GetLastError").set<I, &D::FillMemoryWithValue>(22, "FillMemoryWithValue").set<I, &D::LzDecompress>(24, "LZDecompress");
        return t.finish();
    }();
    vtable = table;
}

void DmaContext::FillMemoryWithValue(std::byte* memory, uint64_t bytes, uint32_t value) {
    {
        std::lock_guard l(live().work);
        if (live().gpu.fill_depth(memory, bytes, value)) return;        // the way titles clear depth textures they placed
    }
    for (uint64_t i = 0; i + 4 <= bytes; i += 4) std::memcpy(memory + i, &value, 4);
    live().gpu.memory_changed(memory, bytes);
}

void* make_dma_context() { return (new DmaContext)->guest(); }

}  // namespace nue::d3d11x::xone
