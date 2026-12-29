#include "container.hpp"

#include "compile_d3d.hpp"
#include "cross.hpp"

#include <iterator>
#include <utility>

namespace nue::legacy::raster::shader {

namespace {

namespace sv = nue::legacy::raster::spirv;

// The numbers of bgfx: UniformType::Vec4, the bits that tell a uniform of the pixel stage and a sampler, and the id of a texture of two dimensions.
constexpr uint8_t kVec4 = 2, kOfPixelStage = 0x10, kIsSampler = 0x20, kTwoDimensions = 2, kVersion = 13;
// Its ids for the attributes, in the order of the vertex stage's inputs: position, color0, color1, texcoord0, texcoord1. Vulkan binds them by this order.
constexpr uint16_t kAttributes[] = {0x0001, 0x0005, 0x0006, 0x0010, 0x0011};
// What a pixel stage writes: one colour of floats. The OpenGL renderer switches the draw buffers off that are not in here.
constexpr uint32_t kWritesOneColor = 0x80000001;

class Bytes {
public:
    std::vector<uint8_t> all;
    void u8(uint32_t v) { all.push_back(uint8_t(v)); }
    void u16(uint32_t v) { u8(v); u8(v >> 8); }
    void u32(uint32_t v) { u16(v); u16(v >> 16); }
    void text(const std::string& s) { u8(uint32_t(s.size())); all.insert(all.end(), s.begin(), s.end()); }
    void begin(char stage, uint32_t writes, uint32_t uniforms) {
        u8(uint8_t(stage)); u8('S'); u8('H'); u8(kVersion);
        u32(0);                                                // what comes in: both stages say 0, so that they belong together
        u32(writes);
        u32(0); u32(0);                                        // no raw buffers
        u16(uniforms);
    }
    void vectors(const char* name, uint32_t count, uint8_t stage) {
        text(name);
        u8(kVec4 | stage);
        u8(count);
        u16(0);
        u16(count);
        u8(0); u8(0); u16(0);
    }
    void texture(const std::string& name, uint32_t place) {
        text(name);
        u8(kIsSampler | kOfPixelStage);
        u8(1);
        u16(place);
        u16(1);
        u8(0); u8(kTwoDimensions); u16(0);
    }
    void code(const std::vector<uint8_t>& bytes) {
        u32(uint32_t(bytes.size()));
        all.insert(all.end(), bytes.begin(), bytes.end());
        u8(0);
    }
};

bool code_for(const sv::Words& module, sv::Model stage, Target target, std::vector<uint8_t>& code, std::string& error) {
    if (target == Target::spirv) {
        for (uint32_t word : module) for (uint32_t n = 0; n < 4; ++n) code.push_back(uint8_t(word >> (8 * n)));
        return true;
    }
    const Language language = target == Target::dxbc ? Language::hlsl : target == Target::glsl ? Language::glsl : target == Target::glsl_es ? Language::glsl_es : Language::msl;
    std::string text;
    if (!cross(module, stage, language, text, error)) return false;
    if (target == Target::dxbc) {
        if (compile_d3d(text, stage == sv::Model::pixel, code, error)) return true;
        error += "\n" + text;
        return false;
    }
    code.assign(text.begin(), text.end());
    return true;
}

}  // namespace

std::string texture_name(uint32_t stage, bool fetched) { return (fetched ? "s_fetch" : "s_tex") + std::to_string(stage); }

std::vector<uint8_t> pack_vertex(const sv::Words& module, Target target, std::string& error) {
    std::vector<uint8_t> code;
    if (!code_for(module, sv::Model::vertex, target, code, error)) return {};
    Bytes b;
    b.begin('V', 0, 1);
    b.vectors(sv::kVertexBlockName, sv::kVertexVectors, 0);
    b.code(code);
    b.u8(uint32_t(std::size(kAttributes)));
    for (uint16_t id : kAttributes) b.u16(id);
    b.u16(sv::kVertexVectors * 16);
    return std::move(b.all);
}

std::vector<uint8_t> pack_pixel(const sv::PixelModule& module, Target target, std::string& error) {
    std::vector<uint8_t> code;
    if (!code_for(module.words, sv::Model::pixel, target, code, error)) return {};
    const uint32_t vectors = module.vectors(), stages = module.stages();
    uint32_t uniforms = vectors ? 1 : 0;
    for (uint32_t n = 0; n < sv::kStages; ++n) uniforms += stages >> n & 1;
    Bytes b;
    b.begin('F', kWritesOneColor, uniforms);
    if (vectors) b.vectors(sv::kPixelBlockName, vectors, kOfPixelStage);
    for (uint32_t n = 0; n < sv::kStages; ++n) if (stages >> n & 1) b.texture(texture_name(n), target == Target::spirv ? sv::kFirstTexture + n : n);
    b.code(code);
    b.u8(0);                                                   // no attributes
    b.u16(vectors * 16);
    return std::move(b.all);
}

}  // namespace nue::legacy::raster::shader
