// The pieces of the backend and what each asks of the others. backend.cpp owns one of each and is the only file that sees them all.
//
//   state.cpp       registers -> PipelineState: blend, depth, raster, viewports, scissors, topology; cached state objects           state.hpp       ps4-gfx-render-state
//   targets.cpp     registers -> ResourceCache::Target: colour targets, depth, fast clears                                          state.hpp       ps4-gfx-render-state
//   primitives.cpp  what the renderer has not: rectangles, quads, fans, polygons                                                    primitives.hpp  ps4-gfx-render-state
//   draw.cpp        one draw or dispatch from end to end; indirect ones                                                                         ps4-gfx-render-draw
//   shaders.cpp     program addresses -> translated shaders, by the hash of the code and the options                                ShaderCache     ps4-gfx-render-draw
//   resources.cpp   descriptors -> resources and views over the title's memory, through d3d11x::PlacedGpu                           ResourceCache   ps4-gfx-render-resources
//   present.cpp     display buffers -> pictures: what was drawn at that address, or what the title's code wrote there                           ps4-gfx-render-resources
//
// Threads: the command processor's calls draw and the rest of Backend, the display's calls Presenter, and the renderer below (PlacedGpu, the adapter over bgfx) takes one caller at a
// time. backend.cpp has one mutex and holds it for the whole of each call it gets from either side. So nothing below backend.cpp locks, and nothing there waits for the title: a wait
// for the GPU is `at_end` with a fence that later calls look at.
#pragma once
#include "module.hpp"

#include "nue_legacy/d3d11x/gpu.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/ps4/gfx/descriptors.hpp"
#include "nue_legacy/ps4/gfx/gcn.hpp"

#include <memory>
#include <optional>

namespace nue::legacy::ps4::gfx {

namespace d3d = nue::d3d11x;

// What a draw binds, resolved to the renderer's objects.
struct BoundView { d3d::ViewId view; uint32_t width = 0, height = 0; };

class ResourceCache {                    // resources.cpp
public:
    virtual ~ResourceCache() = default;
    // Descriptors as shaders use them. A null id: the descriptor is null, or something the renderer has not (said once in the log); the draw goes on without it.
    virtual d3d::ConstantRange constants(const gpu::BufferDescriptor& d) = 0;                                        // read as a uniform buffer
    virtual d3d::ViewId buffer(const gpu::BufferDescriptor& d, bool typed, bool written) = 0;
    virtual d3d::ViewId texture(const gpu::TextureDescriptor& d, gpu::TextureType as, bool written, bool depth_compare) = 0;
    virtual d3d::SamplerId sampler(const uint32_t words[4], uint64_t border_colors) = 0;
    // Geometry: memory with no descriptor.
    virtual d3d::VertexBuffer vertices(uint64_t address, uint64_t bytes, uint32_t stride) = 0;
    virtual d3d::ResourceId indices(uint64_t address, uint64_t bytes, uint32_t& offset) = 0;
    virtual d3d::ResourceId arguments(uint64_t address, uint64_t bytes, uint32_t& offset) = 0;                       // of indirect draws
    // Data the layer makes itself, good until the next one of its kind: the user data registers of a draw, expanded index lists.
    virtual d3d::ConstantRange upload_constants(const void* data, uint32_t bytes) = 0;
    virtual d3d::ResourceId upload_indices(const void* data, uint32_t bytes, uint32_t& offset) = 0;
    // Targets: what the registers say of a colour buffer or of depth. The same memory asked for later as a texture gives the same resource.
    struct Target { uint64_t address = 0, stencil_address = 0; uint32_t width = 0, height = 0, pitch = 0, layers = 1, first_layer = 0, samples = 1, tile_mode = 0; d3d::Format format = d3d::Format::Unknown; bool depth = false, read_only = false; };
    virtual BoundView target(const Target& t) = 0;
    virtual void memory_changed(uint64_t address, uint64_t bytes) = 0;
    virtual void copy(uint64_t to, uint64_t from, uint64_t bytes) = 0;                                               // CP DMA: between resources when both ends are, else in memory
    virtual void fill(uint64_t to, uint32_t value, uint64_t bytes) = 0;
    // The picture at a display buffer's address: the target drawn there, or the memory uploaded (linear or tiled).
    virtual d3d::ResourceId picture(const DisplayBuffer& b) = 0;
    virtual void forget_picture(const DisplayBuffer& b) = 0;                                                         // the title unregistered it
    virtual void end_submission() = 0;                                                                               // forgets what was not used for a while
};
std::unique_ptr<ResourceCache> create_resource_cache(d3d::PlacedGpu& gpu);

struct ShaderVariant { d3d::ShaderId id; gcn::Translated code; };
class ShaderCache {                      // shaders.cpp
public:
    virtual ~ShaderCache() = default;
    // The program at `address` for these options. Null: it cannot be translated (said once); the draw is left out.
    virtual const ShaderVariant* find(uint64_t address, const gcn::TranslateOptions& options) = 0;
    virtual const gcn::Attributes* fetch_shader(uint64_t address) = 0;
};
std::unique_ptr<ShaderCache> create_shader_cache(d3d::Gpu& gpu);

// draw.cpp: follows a ResourcePlace from the user data registers of a stage to the words of the descriptor. Null: a pointer on the way is null or not the title's memory.
const uint32_t* follow(const gpu::Registers& r, gpu::ShaderStage stage, const gcn::ResourcePlace& place, uint32_t words);

}  // namespace nue::legacy::ps4::gfx
