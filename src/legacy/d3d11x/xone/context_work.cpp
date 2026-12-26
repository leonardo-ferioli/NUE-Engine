#include "xone/context.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

static uint32_t high(uint64_t v) { return uint32_t(v >> 32); }

// ---- draws. The console packs two numbers in one register.
void ContextObject::DrawIndexed(uint64_t count_and_first, int32_t base) { topology(); const auto l = work(); to_->draw({high(count_and_first), 1, uint32_t(count_and_first), 0, base, true}); }
void ContextObject::Draw(uint32_t count, uint32_t first) { topology(); const auto l = work(); to_->draw({count, 1, first}); }
void ContextObject::DrawIndexedInstanced(uint64_t count_and_first, uint64_t instance_and_base, uint32_t instances) {
    topology();
    const auto l = work();
    to_->draw({high(count_and_first), instances, uint32_t(count_and_first), high(instance_and_base), int32_t(uint32_t(instance_and_base)), true});
}
void ContextObject::DrawInstanced(uint32_t count, uint64_t instance_and_first, uint32_t instances) { topology(); const auto l = work(); to_->draw({count, instances, uint32_t(instance_and_first), high(instance_and_first)}); }
void ContextObject::DrawIndexedInstancedIndirect(Resource* args, uint32_t offset) { topology(); const auto l = work(); to_->draw_indirect(handle(args), offset, true); }
void ContextObject::DrawInstancedIndirect(Resource* args, uint32_t offset) { topology(); const auto l = work(); to_->draw_indirect(handle(args), offset, false); }
void ContextObject::Dispatch(uint32_t x, uint32_t y, uint32_t z) { const auto l = work(); to_->dispatch(x, y, z); }
void ContextObject::DispatchIndirect(Resource* args, uint32_t offset) { const auto l = work(); to_->dispatch_indirect(handle(args), offset); }

// ---- clears
void ContextObject::ClearRenderTargetView(View* v, const float* c) { const auto l = work(); to_->clear_color(handle(v), {c[0], c[1], c[2], c[3]}); }
void ContextObject::ClearUnorderedAccessViewUint(View* v, const uint32_t* c) { const auto l = work(); to_->clear_storage(handle(v), {c[0], c[1], c[2], c[3]}, false); }
void ContextObject::ClearUnorderedAccessViewFloat(View* v, const uint32_t* c) { const auto l = work(); to_->clear_storage(handle(v), {c[0], c[1], c[2], c[3]}, true); }
void ContextObject::ClearDepthStencilView(View* v, uint32_t flags, float depth, uint32_t stencil) { const auto l = work(); to_->clear_depth(handle(v), flags, depth, uint8_t(stencil)); }

// ---- resources
HResult ContextObject::Map(Resource* r, uint32_t sub, uint32_t type, uint32_t flags, MappedAbi* out) {
    if (!r || !out) return abi::E_InvalidArg;
    const bool no_wait = flags & 0x100000;                              // D3D11_MAP_FLAG_DO_NOT_WAIT
    const auto l = work();
    const Mapped m = to_->map(r->handle(), sub, MapType(type), no_wait);
    *out = {m.bytes.data(), m.row_pitch, m.slice_pitch};
    if (!m.bytes.empty()) return abi::S_Ok;
    if (no_wait) return HResult(0x887A000A);                            // DXGI_ERROR_WAS_STILL_DRAWING
    refused("ID3D11DeviceContext::Map");
    return abi::E_Fail;
}
void ContextObject::Unmap(Resource* r, uint32_t sub) { const auto l = work(); to_->unmap(handle(r), sub); }
void ContextObject::CopySubresourceRegion(Resource* d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, Resource* s, uint32_t ss, const Box* box) {
    const auto l = work();
    to_->copy_region(handle(d), ds, x, y, z, handle(s), ss, box);
}
void ContextObject::CopyResource(Resource* d, Resource* s) { const auto l = work(); to_->copy_resource(handle(d), handle(s)); }
void ContextObject::UpdateSubresource(Resource* r, uint32_t sub, const Box* box, const std::byte* data, uint32_t row, uint32_t slice) {
    const ResourceDesc* d = r ? live().device.describe(r->handle()) : nullptr;
    if (!d || !data || sub >= subresource_count(*d)) return;
    size_t bytes;
    if (d->kind == ResourceKind::Buffer) bytes = box ? (box->right > box->left ? box->right - box->left : 0) : d->width;
    else {
        const FormatInfo f = format_info(d->format);
        const SubresourceLayout l = subresource_layout(*d, sub);
        const uint32_t w = box ? box->right - box->left : l.width, h = box ? box->bottom - box->top : l.height, z = box ? box->back - box->front : l.depth;
        bytes = !w || !h || !z ? 0 : size_t(slice) * (z - 1) + size_t(row) * ((h + f.block - 1) / f.block - 1) + size_t((w + f.block - 1) / f.block) * f.bytes;
    }
    if (!bytes) return;
    const auto l = work();
    to_->update(r->handle(), sub, box, {{data, bytes}, row, slice});
}
void ContextObject::CopyStructureCount(Resource* d, uint32_t offset, View* s) { const auto l = work(); to_->copy_counter(handle(d), offset, handle(s)); }
void ContextObject::GenerateMips(View* v) { const auto l = work(); to_->generate_mips(handle(v)); }
void ContextObject::ResolveSubresource(Resource* d, uint32_t ds, Resource* s, uint32_t ss, uint32_t format) { const auto l = work(); to_->resolve(handle(d), ds, handle(s), ss, Format(format)); }

// ---- lists
void ContextObject::ExecuteCommandList(CommandList* list, uint32_t restore) {
    {
        const auto l = work();
        to_->execute(handle(list), restore != 0);
    }
    if (!restore) forget();
}
HResult ContextObject::FinishCommandList(uint32_t restore, void** out) {
    if (!recorder_) return HResult(0x887A0001);                         // DXGI_ERROR_INVALID_CALL
    if (restore) not_done("ID3D11DeviceContext::FinishCommandList that keeps the state");
    const ListId id = live().device.finish(*recorder_);
    forget();
    if (out) *out = (new CommandList(id))->guest(); else live().device.destroy(id);
    return abi::S_Ok;
}
void ContextObject::Flush() { const auto l = work(); to_->flush(); }

}  // namespace nue::d3d11x::xone
