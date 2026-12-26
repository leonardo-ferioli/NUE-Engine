// The payloads of the command stream. They are part of the trace format (command_stream.hpp): fixed-size fields, no pointers except WhenDoneArgs, which a trace
// that leaves the process has to translate.
#pragma once
#include "nue_legacy/d3d11x/command_stream.hpp"

namespace nue::d3d11x::wire {
struct Header { uint16_t command, zero; uint32_t bytes; };
struct TwoWords { uint32_t a, b; };
struct ThreeWords { uint32_t a, b, c; };
struct Bind { uint32_t stage, first, count, extra; };
struct InheritArgs { uint32_t what, stage, slot, from_stage, from_slot; };
struct BlendArgs { uint32_t blend, mask; std::array<float, 4> factor; };
struct DrawWords { uint32_t count, instances, first, first_instance; int32_t base_vertex; uint32_t indexed; };
struct ClearDepthArgs { uint32_t view, flags; float depth; uint32_t stencil; };
struct UpdateArgs { uint32_t resource, subresource, has_box; Box box; uint32_t row_pitch, slice_pitch; };
struct CopyArgs { uint32_t dst, dst_sub, x, y, z, src, src_sub, has_box; Box box; };
struct ResolveArgs { uint32_t dst, dst_sub, src, src_sub, format; };
struct HintArgs { uint32_t hint, zero; uint64_t argument; };
struct WhenDoneArgs { uint64_t where, value; uint32_t bytes, zero; };
constexpr size_t padded(size_t n) { return (n + 7) & ~size_t(7); }
static_assert(sizeof(ConstantRange) == 12 && sizeof(VertexBuffer) == 12 && sizeof(Viewport) == 24 && sizeof(Rect) == 16 && sizeof(Box) == 24 && sizeof(ViewId) == 4);
}
