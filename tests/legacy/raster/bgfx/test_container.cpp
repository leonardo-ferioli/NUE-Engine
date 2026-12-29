// The container in which bgfx takes a stage. The reader here follows bgfx's own (bgfx/src/bgfx.cpp, createShader, version 13 of the format), not the code that writes it. On Windows every program also goes
// through Microsoft's compiler, which is what Direct3D 11 and 12 get.
#include "device/own_programs.hpp"
#include "programs.hpp"
#include "shader/container.hpp"
#include "spirv/vertex.hpp"

#include "nue_test.h"

#include <string>

using namespace raster_test;
namespace sv = nue::legacy::raster::spirv;
namespace shader = nue::legacy::raster::shader;

namespace {

struct Uniform { std::string name; unsigned type, count, place, places; };
struct Stage {
    std::string magic;
    std::vector<Uniform> uniforms;
    std::vector<uint8_t> code;
    std::vector<unsigned> attributes;
    unsigned size = 0, writes = 0;
    bool whole = false;                                        // every byte was accounted for
};

class Reader {
public:
    explicit Reader(const std::vector<uint8_t>& bytes) : bytes_(bytes) {}
    unsigned number(unsigned count) {
        unsigned v = 0;
        for (unsigned n = 0; n < count; ++n) v |= (at_ < bytes_.size() ? unsigned(bytes_[at_]) : 0u) << (8 * n), ++at_;
        return v;
    }
    std::vector<uint8_t> some(size_t count) {
        std::vector<uint8_t> out;
        if (at_ + count <= bytes_.size()) out.assign(bytes_.begin() + long(at_), bytes_.begin() + long(at_ + count));
        at_ += count;
        return out;
    }
    std::string text(size_t count) { const std::vector<uint8_t> all = some(count); return std::string(all.begin(), all.end()); }
    bool at_the_end() const { return at_ == bytes_.size(); }

private:
    const std::vector<uint8_t>& bytes_;
    size_t at_ = 0;
};

Stage read(const std::vector<uint8_t>& bytes) {
    Reader r(bytes);
    Stage s;
    s.magic = r.text(3);
    CHECK_EQ(r.number(1), 13u);
    CHECK_EQ(r.number(4), 0u);
    s.writes = r.number(4);
    r.number(4);
    r.number(4);
    for (unsigned n = r.number(2); n > 0; --n) {
        Uniform u;
        u.name = r.text(r.number(1));
        u.type = r.number(1);
        u.count = r.number(1);
        u.place = r.number(2);
        u.places = r.number(2);
        CHECK_EQ(r.number(1), 0u);
        CHECK_EQ(r.number(1), (u.type & 0x20) ? 2u : 0u);
        CHECK_EQ(r.number(2), 0u);
        s.uniforms.push_back(u);
    }
    s.code = r.some(r.number(4));
    CHECK_EQ(r.number(1), 0u);
    for (unsigned n = r.number(1); n > 0; --n) s.attributes.push_back(r.number(2));
    s.size = r.number(2);
    s.whole = r.at_the_end();
    return s;
}

}  // namespace

TEST_CASE(vertex_stage) {
    std::string error;
    const sv::Words words = sv::vertex_module();
    const Stage s = read(shader::pack_vertex(words, shader::Target::spirv, error));
    CHECK_STR(error.c_str(), "");
    CHECK(s.whole);
    CHECK_STR(s.magic.c_str(), "VSH");
    CHECK_EQ(s.uniforms.size(), size_t(1));
    CHECK_STR(s.uniforms[0].name.c_str(), "u_raster_vertex");
    CHECK_EQ(s.uniforms[0].type, 2u);                          // UniformType::Vec4
    CHECK_EQ(s.uniforms[0].count, 2u);
    CHECK_EQ(s.uniforms[0].places, 2u);
    CHECK_EQ(s.size, 32u);
    CHECK(s.attributes == (std::vector<unsigned>{0x0001, 0x0005, 0x0006, 0x0010, 0x0011}));       // position, color0, color1, texcoord0, texcoord1 (bgfx/src/vertexlayout.cpp)
    CHECK_EQ(s.code.size(), words.size() * 4);
    for (size_t n = 0; n < s.code.size() && n / 4 < words.size(); ++n) if (s.code[n] != uint8_t(words[n / 4] >> (n % 4 * 8))) { CHECK(!"the words of the module, low byte first"); break; }
}

TEST_CASE(pixel_stage) {
    ProgramBuilder b;
    b.output(b.add(b.add(b.sample(1, b.texcoord()), b.fetch(4, b.extra())), b.mul(b.constant(2), b.target())));
    const sv::PixelModule module = sv::translate(b.finish("three textures"));
    for (const shader::Target target : {shader::Target::spirv, shader::Target::glsl, shader::Target::glsl_es, shader::Target::msl}) {
        std::string error;
        const Stage s = read(shader::pack_pixel(module, target, error));
        CHECK_STR(error.c_str(), "");
        CHECK(s.whole);
        CHECK_STR(s.magic.c_str(), "FSH");
        CHECK_EQ(s.size, 64u);                                 // three constants, and the size of the texture that is fetched
        CHECK(s.attributes.empty());
        CHECK_EQ(s.uniforms.size(), size_t(4));
        if (s.uniforms.size() != 4) continue;
        CHECK_STR(s.uniforms[0].name.c_str(), "u_raster_pixel");
        CHECK_EQ(s.uniforms[0].type, 0x12u);
        CHECK_EQ(s.uniforms[0].count, 4u);
        const unsigned first = target == shader::Target::spirv ? 2 : 0;
        const struct { const char* name; unsigned stage; } textures[] = {{"s_tex1", 1}, {"s_tex4", 4}, {"s_tex8", 8}};
        for (unsigned n = 0; n < 3; ++n) {
            CHECK_STR(s.uniforms[n + 1].name.c_str(), textures[n].name);
            CHECK_EQ(s.uniforms[n + 1].type, 0x30u);           // a sampler of the pixel stage
            CHECK_EQ(s.uniforms[n + 1].place, first + textures[n].stage);
        }
    }
    // Nothing to read: no uniform at all.
    ProgramBuilder plain;
    plain.output(plain.color0());
    std::string error;
    const Stage s = read(shader::pack_pixel(sv::translate(plain.finish("plain")), shader::Target::spirv, error));
    CHECK(s.whole && s.uniforms.empty() && s.size == 0);
}

TEST_CASE(direct3d) {
#ifdef _WIN32
    std::string error;
    const Stage vertex = read(shader::pack_vertex(sv::vertex_module(), shader::Target::dxbc, error));
    CHECK_STR(error.c_str(), "");
    CHECK(vertex.code.size() > 4 && std::memcmp(vertex.code.data(), "DXBC", 4) == 0);
    std::vector<PixelProgram> all;
    for (const SceneProgram& s : scene_programs()) all.push_back(s.program);
    for (const OperationProgram& o : operation_programs()) all.push_back(o.program);
    for (const OperationProgram& o : texture_programs()) all.push_back(o.program);
    for (unsigned n = 0; n < unsigned(gpu::Own::count); ++n) all.push_back(gpu::own_program(gpu::Own(n)));
    for (const PixelProgram& p : all) {
        for (const bool bias : {false, true}) {
            error.clear();
            const std::vector<uint8_t> bytes = shader::pack_pixel(sv::translate(p, bias), shader::Target::dxbc, error);
            if (bytes.empty()) std::printf("  %s: %s\n", p.name.c_str(), error.c_str());
            CHECK(!bytes.empty());
            if (!bytes.empty()) CHECK(read(bytes).code.size() > 4 && std::memcmp(read(bytes).code.data(), "DXBC", 4) == 0);
        }
    }
#else
    std::string error;
    CHECK(shader::pack_vertex(sv::vertex_module(), shader::Target::dxbc, error).empty());
    CHECK(!error.empty());                                     // it says why
#endif
}

TEST_MAIN_BEGIN
RUN(vertex_stage);
RUN(pixel_stage);
RUN(direct3d);
TEST_MAIN_END
