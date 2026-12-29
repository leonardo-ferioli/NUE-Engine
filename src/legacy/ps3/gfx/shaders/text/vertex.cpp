// Vertex programs as text, one slot a line, the vector unit's operation before the scalar one's:
//   3: MUL R1.xyz, v[0], c[12].x | RSQ o[TEX0].w, |R3.x| END
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/isa/vertex.hpp"
#include "shaders/text/words.hpp"

namespace nue::legacy::ps3::rsx {
namespace shaders::vertex {
namespace {

std::string output(uint32_t n) {
    static constexpr const char* kNames[16] = {"HPOS", "COL0", "COL1", "BFC0", "BFC1", "FOGC", "PSIZ", "TEX0", "TEX1", "TEX2", "TEX3", "TEX4", "TEX5", "TEX6", "TEX7", "TEX8"};
    return "o[" + (n < 16 ? std::string(kNames[n]) : std::to_string(n)) + "]";
}

std::string place(const Instruction& in, const char* array, uint32_t n, bool indexed) {
    std::string t = std::string(array) + "[";
    if (indexed) t += "A" + std::to_string(in.address_register) + "." + "xyzw"[in.address_component] + " + ";
    return t + std::to_string(n) + "]";
}

std::string source(const Instruction& in, uint32_t n) {
    const Source& s = in.source[n];
    std::string t;
    switch (s.kind) {
        case Kind::None: t = "?"; break;
        case Kind::Temp: t = "R" + std::to_string(s.temp); break;
        case Kind::Input: t = place(in, "v", in.input, in.input_indexed); break;
        case Kind::Constant: t = place(in, "c", in.constant, in.constant_indexed); break;
    }
    t += swizzle_text(s.swizzle);
    if (s.absolute) t = "|" + t + "|";
    return s.negate ? "-" + t : t;
}

std::string operation(const Instruction& in, bool vector) {
    const char* what = vector ? name(in.vector) : name(in.scalar);
    std::string t = what ? what : "?" + std::to_string(vector ? uint32_t(in.vector) : uint32_t(in.scalar));
    if (in.saturate) t += "_SAT";
    if (in.updates) t += in.condition_register ? "C1" : "C";
    std::string between = " ";
    const auto add = [&](const std::string& part) { t += between + part; between = ", "; };
    const Flow way = vector ? Flow::None : flow(in);
    const uint32_t mask = vector ? in.vector_mask : in.scalar_mask, temp = vector ? in.vector_temp : in.scalar_temp;
    const bool addresses = vector && (in.vector == Vector::ARL || in.vector == Vector::ARR || in.vector == Vector::ARA);
    const bool stacks = !vector && (in.scalar == Scalar::PSH || in.scalar == Scalar::POP), by_bit = in.scalar == Scalar::BRB || in.scalar == Scalar::CLB;
    if (way == Flow::None && !stacks) {
        if (temp != kNoTemp) add((addresses ? "A" : "R") + std::to_string(temp) + mask_text(mask));
        if (in.output != kNoOutput && in.output_from_vector == vector) add(output(in.output) + mask_text(mask));
        if (between == " ") add("RC" + mask_text(mask));
    }
    if (way == Flow::Jump || way == Flow::Call) add(std::to_string(in.target));
    if (way == Flow::ComputedJump) add(place(in, "slot ", 0, true));
    if (way != Flow::None && by_bit) add(std::string(in.boolean_sense ? "" : "!") + "b[" + std::to_string(in.boolean) + "]");
    else if (in.tests) t += " " + condition_text(in.condition, in.condition_register, in.condition_swizzle);
    if (vector) {
        const uint32_t read = sources_read(in.vector);
        for (uint32_t i = 0; i < 3; ++i) if (read >> i & 1) add(source(in, i));
        if (in.vector == Vector::TXL) add("texture[" + std::to_string(in.texture) + "]");
        if (in.vector == Vector::ARA) add("A" + std::to_string(in.address_register));
    } else if (reads_source(in.scalar)) add(source(in, 2));
    else if (stacks) add("A" + std::to_string(in.address_register));
    return t;
}

}  // namespace
}  // namespace shaders::vertex

std::string disassemble_vertex(std::span<const std::array<uint32_t, 4>> program) {
    using namespace shaders::vertex;
    std::string text;
    for (size_t i = 0; i < program.size(); ++i) {
        const Instruction in = decode(program[i]);
        const bool vector = in.vector != Vector::NOP, scalar = in.scalar != Scalar::NOP;
        text += std::to_string(i) + ": ";
        if (vector) text += operation(in, true);
        if (vector && scalar) text += " | ";
        if (scalar) text += operation(in, false);
        if (!vector && !scalar) text += "NOP";
        text += in.end ? " END\n" : "\n";
    }
    return text;
}

}  // namespace nue::legacy::ps3::rsx
