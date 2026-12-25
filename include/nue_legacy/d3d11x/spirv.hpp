// DXBC -> SPIR-V. The result is a SPIR-V 1.0 module with one entry point, "main", plus everything the renderer has to know to bind it: which slots the shader
// reads and which binding number each one got. Bindings are dense: a shader that uses t0 and t116 takes two bindings, which is what keeps it inside the limits
// of mobile drivers. No optional extension is used unless an option asks for it. See docs/LEGACY_D3D11X.md, "Shaders".
#pragma once
#include "nue_legacy/d3d11x/dxbc.hpp"

namespace nue::d3d11x {

enum class BindingKind : uint32_t {
    ConstantBuffer,           // b#: uniform buffer of vec4
    ConstantBufferStorage,    // b# that is larger than Options::max_uniform_range: the same data as a read-only storage buffer
    Texture,                  // t#: sampled image, without a sampler
    TexelBuffer,              // t#: typed buffer
    StorageRead,              // t#: raw or structured buffer (read-only storage buffer)
    Sampler,                  // s#
    StorageTexture,           // u#: image
    StorageTexelBuffer,       // u#: typed buffer
    StorageBuffer,            // u#: raw or structured buffer
    StorageCounter,           // u#: the hidden counter of an append/consume buffer (one 32-bit word)
};

struct ShaderBinding {
    BindingKind kind = BindingKind::ConstantBuffer;
    uint32_t slot = 0;                                      // Direct3D slot (b#, t#, s#, u#)
    uint32_t binding = 0;                                   // SPIR-V binding, dense from Options::first_binding
    dxbc::ResourceDim dim = dxbc::ResourceDim::Unknown;
    dxbc::ReturnType type = dxbc::ReturnType::None;
    uint32_t size = 0;                                      // constant buffer: bytes the shader declares; structured buffer: stride
    bool comparison = false;                                // texture: read with a comparison sampler; sampler: used for comparisons
    bool written = false;                                   // u#
};

struct ShaderInput {                                        // vertex shader: one attribute; location = Direct3D register
    std::string semantic;
    uint32_t semantic_index = 0, location = 0, component_type = 0, mask = 0;   // component_type: 1 uint, 2 int, 3 float
};

struct TranslateOptions {
    uint32_t descriptor_set = 0;
    uint32_t first_binding = 0;
    uint32_t max_uniform_range = 65536;     // bytes; larger constant buffers become ConstantBufferStorage (Vulkan guarantees only 16384)
    bool draw_parameters = false;           // subtract base vertex and start instance from SV_VertexID / SV_InstanceID, as Direct3D defines them. Needs shaderDrawParameters.
    bool demote_discard = false;            // SPV_EXT_demote_to_helper_invocation: derivatives stay valid after a discard, as in Direct3D
    bool names = false;                     // debug names
};

struct TranslatedShader {
    dxbc::ShaderKind kind = dxbc::ShaderKind::Pixel;
    std::vector<uint32_t> spirv;
    std::vector<ShaderBinding> bindings;
    std::vector<ShaderInput> inputs;        // vertex shaders only
    uint32_t color_outputs = 0;             // pixel: bit n = SV_Target<n> is written
    bool writes_depth = false, uses_discard = false, uses_vertex_id = false, uses_instance_id = false;
    std::array<uint32_t, 3> group_size{};   // compute
};

struct TranslateResult { bool ok = false; std::string error; };

TranslateResult translate(const dxbc::Shader& shader, const TranslateOptions& options, TranslatedShader& out);
TranslateResult translate(std::span<const std::byte> container, const TranslateOptions& options, TranslatedShader& out);

}  // namespace nue::d3d11x
