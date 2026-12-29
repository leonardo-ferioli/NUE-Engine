// Fragment programs as text, one instruction a line behind the number of its slot, with its constant written out:
//   4: MULH_SAT H0.xyz (GT0.x), f[TEX1], {1, 0.5, 0, 1}.y
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/isa/fragment.hpp"
#include "shaders/text/words.hpp"

#include <bit>
#include <cstdio>

namespace nue::legacy::ps3::rsx {
namespace shaders::fragment {
namespace {

std::string number(float v) {
    char t[32];
    std::snprintf(t, sizeof t, "%g", double(v));
    return t;
}

std::string input(const Instruction& in) {
    static constexpr const char* kNames[16] = {"WPOS", "COL0", "COL1", "FOGC", "TEX0", "TEX1", "TEX2", "TEX3", "TEX4", "TEX5", "TEX6", "TEX7", "TEX8", "TEX9", "FACING", "15"};
    const std::string which = in.indexed ? "TEX(aL + " + std::to_string(in.displacement) + ")" : std::string(kNames[in.input & 15]);
    return "f[" + which + "]" + (in.no_perspective ? "/w" : "");
}

std::string source(const Instruction& in, uint32_t n, const Words& constant) {
    static constexpr const char* kPrecisions[8] = {"", "<half>", "<fx12>", "<fx9>", "<sat>", "", "<6>", "<7>"};
    const Source& s = in.source[n];
    std::string t;
    switch (s.kind) {
        case Kind::Temp: t = std::string(s.half ? "H" : "R") + std::to_string(s.index); break;
        case Kind::Input: t = input(in); break;
        case Kind::Constant:
            for (uint32_t i = 0; i < 4; ++i) t += (i ? ", " : "{") + number(std::bit_cast<float>(constant[i]));
            t += "}";
            break;
        case Kind::None: t = "?"; break;
    }
    t += swizzle_text(s.swizzle);
    if (s.absolute) t = "|" + t + "|";
    return (s.negate ? "-" : "") + t + kPrecisions[s.precision & 7];
}

std::string line(const Instruction& in, const Words& constant) {
    static constexpr const char* kPrecisions[4] = {"R", "H", "X", "B"};
    static constexpr const char* kScales[8] = {"", "_m2", "_m4", "_m8", "_scale4", "_d2", "_d4", "_d8"};
    const char* what = name(in.op);
    std::string t = what ? what : "?" + std::to_string(uint32_t(in.op));
    const std::string condition = is_conditional(in) ? " " + condition_text(in.condition, in.condition_tested, in.condition_swizzle) : "";
    if (is_flow(in.op)) {
        t += condition;
        if (in.op == Op::CAL) t += " " + std::to_string(in.else_slot);
        if (in.op == Op::IFE) t += " else " + std::to_string(in.else_slot) + " end " + std::to_string(in.end_slot);
        if (in.op == Op::LOOP) t += " " + std::to_string(in.count) + " times from " + std::to_string(in.initial) + " by " + std::to_string(in.increment) + " end " + std::to_string(in.end_slot);
        if (in.op == Op::REP) t += " " + std::to_string(in.count) + " times end " + std::to_string(in.end_slot);
        return t;
    }
    if (in.op == Op::KIL || in.op == Op::NOP || in.op == Op::FENCT || in.op == Op::FENCB) return t + condition;
    t += kPrecisions[uint32_t(in.precision) & 3];
    if (in.sets_condition) t += in.condition_written ? "C1" : "C";
    t += kScales[in.scale & 7];
    if (in.expands) t += "_bx2";
    if (in.saturate) t += "_SAT";
    t += " " + (in.no_destination ? std::string("RC") : std::string(in.destination_half ? "H" : "R") + std::to_string(in.destination)) + mask_text(in.mask) + condition;
    const uint32_t read = sources_read(in.op);
    for (uint32_t i = 0; i < 3; ++i) if (read >> i & 1) t += ", " + source(in, i, constant);
    if (is_texture(in.op)) t += ", texture[" + std::to_string(in.texture) + "]";
    return t;
}

}  // namespace
}  // namespace shaders::fragment

std::string disassemble_fragment(std::span<const uint8_t> memory) {
    using namespace shaders::fragment;
    const auto read = [&](uint32_t slot, Words& to) {
        if ((uint64_t(slot) + 1) * 16 > memory.size()) return false;
        to = read_slot(memory.data() + size_t(slot) * 16);
        return true;
    };
    std::vector<Instruction> program;
    std::string error, text;
    const bool whole = walk(read, program, error);
    for (const Instruction& in : program) {
        Words constant{};
        if (in.constant_slot != kNone) read(in.constant_slot, constant);
        text += std::to_string(in.slot) + ": " + line(in, constant) + (in.end ? " END\n" : "\n");
    }
    return whole ? text : text + error + "\n";
}

}  // namespace nue::legacy::ps3::rsx
