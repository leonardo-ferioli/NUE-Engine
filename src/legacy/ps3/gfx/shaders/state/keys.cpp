// What of the registers changes the code. As little as possible: every bit in a key is a second shader for the same program.
#include "nue/core.h"
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/isa/vertex.hpp"
#include "shaders/state/registers.hpp"

#include <atomic>

namespace nue::legacy::ps3::rsx {
using namespace shaders;

namespace {

// One line for each register and value, or a game would write one with every draw.
bool unknown(const char* what, uint32_t value) {
    static std::atomic<uint32_t> last{0};
    if (last.exchange(value) != value) nue_log_write(NUE_LOG_WARN, "ps3_gfx.shaders", nullptr, 0, "unknown %s: %08X", what, unsigned(value));
    return false;
}

uint32_t attributes_read(const VertexKey& key) {
    uint32_t read = 0;
    for (const auto& words : key.program) {
        const vertex::Instruction in = vertex::decode(words);
        bool reads = false;
        for (uint32_t i = 0; i < 3; ++i) {
            const bool used = (vertex::sources_read(in.vector) >> i & 1) || (i == 2 && vertex::reads_source(in.scalar));
            reads |= used && in.source[i].kind == vertex::Kind::Input;
        }
        if (reads) read |= in.input_indexed ? 0xFFFF : 1u << in.input;
    }
    return read;
}

}  // namespace

void read_key(const State& state, VertexKey& key) {
    scan_vertex_program(state.vertex_program, state[kProgramStart], key);        // when it fails the program is empty, and translate_vertex says so
    key.output_mask = state[kOutputMask] & 0x3FFFFF;
    key.inputs = 0;
    for (uint32_t i = 0; i < 16; ++i) if (state[kVertexArrayFormat + i * 4] >> 4 & 15) key.inputs |= 1u << i;
    key.inputs &= attributes_read(key);
}

bool read_key(const State& state, bool points, FragmentKey& key) {
    bool known = true;
    key.control = state[kShaderControl] & 0x4E;                                  // whether the colours are r or h registers, and whether r1.z is the depth

    key.alpha_test = 0;
    if (state[kAlphaTest] & 1) {
        const uint32_t function = state[kAlphaFunction];
        if (function < 0x200 || function > 0x207) known = unknown("alpha function", function);
        else if (function != 0x207) key.alpha_test = function | (holds_floats(state[kSurfaceFormat]) ? 0 : kAlphaBytes);
    }

    const uint32_t fog = state[kFogMode];
    key.fog = 0;
    if (fog == 0 || fog == 0x2601 || (fog >= 0x0800 && fog <= 0x0804)) key.fog = fog;
    else known = unknown("fog mode", fog);

    const uint32_t sprites = state[kPointSprites];
    key.point_sprites = points && (sprites & 1) ? sprites & 0x3FF01 : 0;
    key.two_sided = state[kTwoSidedColor] & 1;
    key.flat = state[kShadeModel] == 0x1D00;
    key.srgb = state[kShaderPacker] != 0;

    switch (state[kColorTarget]) {
        case 0x00: key.targets = 0; break;
        case 0x01: case 0x02: key.targets = 1; break;                            // the first or the second surface: one colour all the same
        case 0x13: key.targets = 3; break;
        case 0x17: key.targets = 7; break;
        case 0x1F: key.targets = 15; break;
        default: key.targets = 1; known = unknown("set of colour targets", state[kColorTarget]);
    }

    key.plane_coordinates = key.centroid = 0;
    for (uint32_t i = 0; i < 10; ++i) {
        const uint32_t control = state[kCoordinateControl + i * 4];
        key.plane_coordinates |= uint16_t((control & 1) << i);
        key.centroid |= uint16_t((control >> 4 & 1) << i);
    }
    return known;
}

}  // namespace nue::legacy::ps3::rsx
