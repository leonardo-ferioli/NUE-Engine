// Arithmetic as text: "x: MUL R1.x, R2.y, C3.z CLAMP".
#include "shaders/microcode/disassemble.hpp"

#include <bit>

namespace nue::legacy::wiiu::latte::microcode {

static const char* index_name(uint8_t i) {
    static constexpr const char* kNames[] = {"AR.x", "AR.y", "AR.z", "AR.w", "AL", "GLOBAL", "GLOBAL + AR.x", "?"};
    return kNames[i & 7];
}

static std::string operand(const Operand& o, uint8_t index) {
    std::string t;
    const char* relative = index_name(index);
    const auto register_name = [&](const char* name, uint32_t n) { if (o.relative) append(t, "%s[%u + %s]", name, n, relative); else append(t, "%s%u", name, n); };
    bool channel = true;
    if (o.select < source::KCACHE0) register_name("R", o.select);
    else if (o.select < source::KCACHE1) register_name("KC0_", o.select - source::KCACHE0);
    else if (o.select < source::KCACHE_END) register_name("KC1_", o.select - source::KCACHE1);
    else if (o.select >= source::FILE) register_name("C", o.select - source::FILE);
    else switch (o.select) {
        case source::ZERO: t = "0"; channel = false; break;
        case source::ONE: t = "1.0"; channel = false; break;
        case source::ONE_INT: t = "1"; channel = false; break;
        case source::MINUS_ONE_INT: t = "-1"; channel = false; break;
        case source::HALF: t = "0.5"; channel = false; break;
        case source::ONE_DOUBLE_LOW: t = "1.0:low"; channel = false; break;
        case source::ONE_DOUBLE_HIGH: t = "1.0:high"; channel = false; break;
        case source::HALF_DOUBLE_LOW: t = "0.5:low"; channel = false; break;
        case source::HALF_DOUBLE_HIGH: t = "0.5:high"; channel = false; break;
        case source::LITERAL: append(t, "(0x%08X, %g)", o.literal, double(std::bit_cast<float>(o.literal))); channel = false; break;
        case source::PV: t = "PV"; break;
        case source::PS: t = "PS"; channel = false; break;
        default: append(t, "?%u", o.select); break;
    }
    if (channel) { t += '.'; t += "xyzw"[o.channel]; }
    if (o.absolute) t = "|" + t + "|";
    return o.negate ? "-" + t : t;
}

std::string text(const Group& g) {
    static constexpr const char* kOutput[] = {"", "*2", "*4", "/2"};
    std::string t;
    for (const Alu& i : g.instructions) {
        std::string target;
        if (!i.write) target = "____";
        else if (i.target_relative) append(target, "R[%u + %s].%c", i.target, index_name(i.index), "xyzw"[i.channel]);
        else append(target, "R%u.%c", i.target, "xyzw"[i.channel]);
        append(t, "%c: %s%s %s", "xyzwt"[i.unit], i.info->name, kOutput[i.output & 3], target.c_str());
        for (uint32_t s = 0; s < i.info->operands; ++s) t += ", " + operand(i.source[s], i.index);
        if (i.clamp) t += " CLAMP";
        if (i.predicate == 2) t += " PRED(0)";
        if (i.predicate == 3) t += " PRED(1)";
        if (i.update_execute) t += " UPDATE_EXEC";
        if (i.update_predicate) t += " UPDATE_PRED";
        t += '\n';
    }
    return t;
}

}  // namespace nue::legacy::wiiu::latte::microcode
