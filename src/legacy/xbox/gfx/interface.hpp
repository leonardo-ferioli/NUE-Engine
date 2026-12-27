// How the shader generators, the textures and the draws meet. Each side is three functions: a key made of the state it depends on, the shader of a key, and the constants
// for the present state. A key is compared and hashed as words, so the caches are the same everywhere and a key can be written into a trace.
//
//   Bindings of both stages: constant buffer b0 (ConstantBuffer, array of vec4), and in the fragment shader textures t0 to t3 with samplers s0 to s3 (Texture, Sampler).
//   Their numbers in SPIR-V: descriptor set 0, and in each stage dense from binding 0: b0 first, then for each texture stage the shader reads its texture and its sampler.
//   TranslatedShader::bindings lists them all (kind ConstantBuffer with its size in bytes, Texture with dim and type Float, Sampler; slot is the number after b, t, s),
//   `kind` says which stage it is, and a vertex shader lists its `inputs` (location, component_type 3, mask 15). Entry point "main", SPIR-V 1.0.
//   Between the stages, all vec4, by location: 0 diffuse, 1 specular, 2 back diffuse, 3 back specular, 4 fog in x, 5 to 8 texture coordinates 0 to 3.
//   Vertex input: location = attribute number (0 position, 1 weight, 2 normal, 3 diffuse, 4 specular, 5 fog, 6 point size, 7 back diffuse, 8 back specular,
//   9 to 12 texture coordinates, 13 to 15), always a vec4 of floats: vertex/fetch.hpp has converted it.
//
// Every function here has a body from the start, which does nothing (vertex/shader.cpp, vertex/fetch.cpp, fragment/shader.cpp, texture/cache.cpp, draw/renderer.cpp): the
// module links while its parts are being written, and each part takes its file over.
#pragma once
#include "kelvin/state.hpp"

#include "nue_legacy/d3d11x/gpu.hpp"
#include "nue_legacy/xbox/device.hpp"

namespace nue::legacy::xbox::gfx {

using Key = std::vector<uint32_t>;
using Constants = std::vector<std::array<float, 4>>;

struct TargetSize { uint32_t width = 0, height = 0; float depth_maximum = 16777215.0f; };      // in the game's pixels, without multisampling

// ---- vertex/       a vertex program or the fixed function. Shaders write the clip position of Direct3D: y up, depth 0 to w
// `attributes`: the ones that Vertices has, one bit each. The others are the same for every vertex: their present values are among the constants.
Key vertex_key(const KelvinState& state, uint32_t attributes);
nue::d3d11x::TranslatedShader vertex_shader(const Key& key);
void vertex_constants(const KelvinState& state, const TargetSize& target, Constants& out);

// Vertices of a batch, read from the game's arrays or from the stream, as lists and strips that a modern renderer draws.
struct Vertices {
    uint32_t attributes = 0;                                        // in `values`, in the order of their numbers
    uint32_t count = 0;                                             // of vertices
    std::vector<std::array<float, 4>> values;                       // count times the number of attributes, vertex after vertex
    std::vector<uint32_t> indices;                                  // empty: the vertices in order
    nue::d3d11x::Topology topology = nue::d3d11x::Topology::TriangleList;       // fans, quads, polygons and loops have become lists and strips
};
// False: nothing to draw, or an array outside RAM (said once in the log).
bool fetch_vertices(const KelvinState& state, const Batch& batch, DeviceHost& host, Vertices& out);

// ---- fragment/     texture stage programs, register combiners, fog, alpha test
Key fragment_key(const KelvinState& state);
nue::d3d11x::TranslatedShader fragment_shader(const Key& key);
void fragment_constants(const KelvinState& state, const TargetSize& target, Constants& out);

// ---- texture/      a texture of a stage, in the renderer
class TextureCache {
public:
    virtual ~TextureCache() = default;
    struct Bound { nue::d3d11x::ViewId view; nue::d3d11x::SamplerId sampler; };
    virtual Bound bind(const KelvinState& state, unsigned stage) = 0;                           // both null: the stage is off
    virtual void changed(uint32_t physical, uint32_t bytes) = 0;                                // the chip wrote there: a target was drawn, a blit
    virtual void end_frame() = 0;                                                               // forgets what was not used for a while
};
// `surfaces` answers a texture that lies where a target was drawn; null when it does not know one. Ids come from `ids`, one counter for the whole module.
struct Ids { uint32_t next = 1; template <class H> H make() { return H{next++}; } };
class SurfaceSource { public: virtual ~SurfaceSource() = default; virtual nue::d3d11x::ViewId as_texture(uint32_t physical, uint32_t width, uint32_t height, uint32_t format) = 0; };
std::unique_ptr<TextureCache> make_texture_cache(nue::d3d11x::Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids);

// ---- draw/
std::unique_ptr<Renderer> make_renderer(nue::d3d11x::Gpu& gpu, DeviceHost& host);

}  // namespace nue::legacy::xbox::gfx
