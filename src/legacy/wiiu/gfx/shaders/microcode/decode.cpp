// Control flow: which instructions belong to the program, and the clause of each.
#include "shaders/microcode/program.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace nue::legacy::wiiu::latte::microcode {

bool say(std::string* error, const char* format, ...) {
    if (error) {
        char line[256];
        va_list a;
        va_start(a, format);
        std::vsnprintf(line, sizeof line, format, a);
        va_end(a);
        *error = line;
    }
    return false;
}

const Cf* Program::at(uint32_t index) const {
    const auto it = std::lower_bound(cf.begin(), cf.end(), index, [](const Cf& c, uint32_t i) { return c.index < i; });
    return it != cf.end() && it->index == index ? &*it : nullptr;
}

// Words of the three kinds of control flow instruction. Bits 28 and 29 of the second word tell them apart.
static void decode_alu_start(uint32_t w0, uint32_t w1, Cf& i) {
    i.kind = CfKind::Alu;
    i.op = uint8_t(bits(w1, 26, 4));
    i.address = bits(w0, 0, 22);
    i.alu.kcache[0] = {uint8_t(bits(w0, 22, 4)), uint8_t(bits(w0, 30, 2)), uint8_t(bits(w1, 2, 8))};
    i.alu.kcache[1] = {uint8_t(bits(w0, 26, 4)), uint8_t(bits(w1, 0, 2)), uint8_t(bits(w1, 10, 8))};
    i.count = uint8_t(bits(w1, 18, 7) + 1);                    // in units of 8 bytes: instructions and pairs of literals
    i.alu.other_constants = bits(w1, 25, 1) != 0;
}
static void decode_export(uint32_t w0, uint32_t w1, Cf& i) {
    i.kind = CfKind::Export;
    i.op = uint8_t(bits(w1, 23, 7));
    Export& e = i.exports;
    e.op = i.op;
    e.base = uint16_t(bits(w0, 0, 13));
    e.type = uint8_t(bits(w0, 13, 2));
    e.source = uint8_t(bits(w0, 15, 7));
    e.source_relative = bits(w0, 22, 1) != 0;
    e.index = uint8_t(bits(w0, 23, 7));
    e.element = uint8_t(bits(w0, 30, 2));
    e.burst = uint8_t(bits(w1, 17, 4) + 1);
    if (i.op == mem::EXPORT || i.op == mem::EXPORT_DONE) {
        for (uint32_t c = 0; c < 4; ++c) e.select[c] = uint8_t(bits(w1, 3 * c, 3));
    } else {
        e.array_size = uint16_t(bits(w1, 0, 12));
        e.mask = uint8_t(bits(w1, 12, 4));
    }
}
static void decode_flow(uint32_t w0, uint32_t w1, Cf& i) {
    i.op = uint8_t(bits(w1, 23, 7));
    i.address = w0;
    i.pop = uint8_t(bits(w1, 0, 3));
    i.constant = uint8_t(bits(w1, 3, 5));
    i.condition = uint8_t(bits(w1, 8, 2));
    i.count = uint8_t((bits(w1, 10, 3) | bits(w1, 19, 1) << 3) + 1);
    i.call_count = uint8_t(bits(w1, 13, 6));
}

// One run of instructions that lie together: from `start` to the end of the program or, for a subroutine, to its last RETURN.
static bool decode_run(std::span<const uint32_t> words, uint32_t start, Program& out, std::string* error) {
    uint32_t furthest = start;                                  // the last place that a jump of this run goes to: the run does not end before it
    for (uint32_t index = start;; ++index) {
        if (size_t(index) * 2 + 2 > words.size()) return say(error, "the control flow goes on past the end of the program (%u units of 8 bytes)", unsigned(words.size() / 2));
        const uint32_t w0 = words[index * 2], w1 = words[index * 2 + 1];
        Cf i;
        i.index = index;
        i.whole_quad = bits(w1, 30, 1) != 0;
        i.barrier = bits(w1, 31, 1) != 0;
        if (bits(w1, 28, 2) >= 2) {
            decode_alu_start(w0, w1, i);
            if (!clause_name(i.op)) return say(error, "CF %u: ALU_EXT, more windows of constants, is not an instruction of this processor", index);
            std::string why;
            if (!decode_alu(words, i.address, i.count, i.alu.groups, &why)) return say(error, "CF %u: %s", index, why.c_str());
        } else {
            i.last = bits(w1, 21, 1) != 0;
            i.valid_pixels = bits(w1, 22, 1) != 0;
            if (bits(w1, 28, 2) == 1) {
                decode_export(w0, w1, i);
                if (!memory_name(i.op)) return say(error, "CF %u: there is no export instruction 0x%02X", index, i.op);
            } else {
                decode_flow(w0, w1, i);
                if (!cf_name(i.op)) return say(error, "CF %u: there is no control flow instruction 0x%02X", index, i.op);
                const bool texture = i.op == cf::TEX || i.op == cf::TEX_ACK;
                if (texture || i.op == cf::VTX || i.op == cf::VTX_TC || i.op == cf::VTX_ACK || i.op == cf::VTX_TC_ACK) {
                    i.kind = CfKind::Fetch;
                    std::string why;
                    if (!decode_fetches(words, i.address, i.count, !texture, i.fetch, &why)) return say(error, "CF %u: %s", index, why.c_str());
                } else if (i.op == cf::CALL) {
                    if (size_t(i.address) * 2 >= words.size()) return say(error, "CF %u: CALL to %u, which is outside of the program", index, i.address);
                    if (std::find(out.subroutines.begin(), out.subroutines.end(), i.address) == out.subroutines.end()) out.subroutines.push_back(i.address);
                } else if (i.op == cf::JUMP || i.op == cf::PUSH || i.op == cf::PUSH_ELSE || i.op == cf::ELSE || i.op == cf::POP_JUMP || i.op == cf::POP_PUSH ||
                           i.op == cf::POP_PUSH_ELSE) {
                    if (size_t(i.address) * 2 >= words.size()) return say(error, "CF %u: %s to %u, which is outside of the program", index, cf_name(i.op), i.address);
                    if (i.address > index) furthest = std::max(furthest, i.address);
                }
            }
        }
        const bool ends = i.last || (i.kind == CfKind::Flow && (i.op == cf::END_PROGRAM || (i.op == cf::RETURN && i.condition == 0)));
        out.cf.push_back(std::move(i));
        // The end of the program ends it wherever it stands. A RETURN inside a condition does not: something further on is jumped to.
        if (ends && (out.cf.back().last || out.cf.back().op == cf::END_PROGRAM || index >= furthest)) return true;
    }
}

bool decode(std::span<const uint32_t> words, Program& out, std::string* error) {
    out = {};
    if (words.size() < 2) return say(error, "the program is empty");
    if (!decode_run(words, 0, out, error)) return false;
    for (size_t n = 0; n < out.subroutines.size(); ++n) {      // the list grows while they are read
        const uint32_t start = out.subroutines[n];
        const bool known = std::any_of(out.cf.begin(), out.cf.end(), [&](const Cf& c) { return c.index == start; });
        if (!known && !decode_run(words, start, out, error)) return false;
    }
    std::stable_sort(out.cf.begin(), out.cf.end(), [](const Cf& a, const Cf& b) { return a.index < b.index; });
    out.cf.erase(std::unique(out.cf.begin(), out.cf.end(), [](const Cf& a, const Cf& b) { return a.index == b.index; }), out.cf.end());    // two runs that meet
    return true;
}

}  // namespace nue::legacy::wiiu::latte::microcode
