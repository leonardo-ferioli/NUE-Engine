// What the parts of the module stand on: a module of the shader writer, the vertex program interpreter, the state's views.
#include "interface.hpp"
#include "legacy/xbox/test_machine.hpp"
#include "nue_legacy/d3d11x/null_gpu.hpp"
#include "nue_legacy/xbox/gfx/nv2a.hpp"
#include "nue_test.h"
#include "nv2a_vsh_emulator.h"
#include "spirv/module.hpp"

#include <memory>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;

TEST_CASE(state) {
    KelvinState s;
    s.registers[kVertexMode / 4] = 2;
    s.registers[(kTextureFormat + 0x40 * 2) / 4] = 0x0A0B1229;
    const float f = 1.5f;
    std::memcpy(&s.registers[kFogParameters / 4], &f, 4);
    CHECK(s.uses_program());
    CHECK_EQ(s.texture(2, kTextureFormat) >> 8 & 0xFF, 0x12u);
    CHECK_EQ(s.getf(kFogParameters), 1.5f);
    CHECK_EQ(s.bits((kTextureFormat + 0x80), 20, 4), 0x0u);
    CHECK_EQ(s.bits((kTextureFormat + 0x80), 16, 4), 0xBu);
}
TEST_CASE(writer) {
    spv::Module m;
    m.capability(spv::CapShader);
    const spv::Id out = m.global(spv::Output, m.t_vec(m.t_float(), 4));
    m.decorate(out, {spv::DecLocation, 0});
    m.op(spv::OpStore, {out, m.construct(m.t_vec(m.t_float(), 4), {m.f32(1), m.f32(0), m.f32(0), m.f32(1)})});
    m.op(spv::OpReturn, {});
    m.execution_mode({7});
    const std::vector<uint32_t> words = m.finish(4);
    CHECK(words.size() > 20 && words[0] == 0x07230203);
}
TEST_CASE(interpreter) {
    // MOV oPos, v0 with the last instruction's bit: words as the console's assembler writes them
    static const uint32_t program[] = {0x00000000, 0x0020001B, 0x0836106C, 0x2070F801};
    Nv2aVshProgram p;
    CHECK(nv2a_vsh_parse_program(&p, program, 1) == NV2AVPR_SUCCESS);
    static Nv2aVshCPUFullExecutionState full;
    Nv2aVshExecutionState state = nv2a_vsh_emu_initialize_full_execution_state(&full);
    full.input_regs[0] = 3; full.input_regs[1] = 4; full.input_regs[2] = 5; full.input_regs[3] = 1;
    nv2a_vsh_emu_execute(&state, &p);
    CHECK(full.output_regs[0] == 3 && full.output_regs[1] == 4 && full.output_regs[2] == 5 && full.output_regs[3] == 1);
    nv2a_vsh_program_destroy(&p);
}
TEST_CASE(chip) {
    xbox_test::TestMachine machine;
    nue::d3d11x::NullGpu gpu;
    Nv2a chip(machine, gpu, {.threaded = false});
    chip.write(0x140, 4, 1);
    chip.finish();
    CHECK(!machine.line(kIrqGfx));
}

// Every function of interface.hpp has a body, whoever has written it by now.
TEST_CASE(parts) {
    xbox_test::TestMachine machine;
    nue::d3d11x::NullGpu gpu;
    KelvinState s;
    s.registers[kVertexMode / 4] = 2;
    CHECK(!vertex_key(s, 1).empty() && !fragment_key(s).empty());
    CHECK(vertex_shader(vertex_key(s, 1)).kind == nue::d3d11x::dxbc::ShaderKind::Vertex);
    CHECK(fragment_shader(fragment_key(s)).kind == nue::d3d11x::dxbc::ShaderKind::Pixel);
    Constants constants;
    vertex_constants(s, {640, 480}, constants);
    fragment_constants(s, {640, 480}, constants);
    Vertices vertices;
    CHECK(!fetch_vertices(s, Batch(), machine, vertices));                          // nothing to draw
    Ids ids;
    const std::unique_ptr<TextureCache> textures = make_texture_cache(gpu, machine.ram(), nullptr, ids);
    const std::unique_ptr<Renderer> renderer = make_renderer(gpu, machine);
    CHECK(textures && renderer);
    textures->end_frame();
    renderer->finish();
}

TEST_MAIN_BEGIN
    RUN(state);
    RUN(writer);
    RUN(interpreter);
    RUN(chip);
    RUN(parts);
TEST_MAIN_END
