// Clauses of arithmetic: groups of up to five instructions, the unit of each, and the literals behind the group.
#include "shaders/microcode/program.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte::microcode {

static bool decode_one(uint32_t w0, uint32_t w1, Alu& i, std::string* error) {
    const bool relative[2] = {bits(w0, 9, 1) != 0, bits(w0, 22, 1) != 0};
    i.source[0] = {uint16_t(bits(w0, 0, 9)), uint8_t(bits(w0, 10, 2)), relative[0], bits(w0, 12, 1) != 0, false, 0};
    i.source[1] = {uint16_t(bits(w0, 13, 9)), uint8_t(bits(w0, 23, 2)), relative[1], bits(w0, 25, 1) != 0, false, 0};
    i.index = uint8_t(bits(w0, 26, 3));
    i.predicate = uint8_t(bits(w0, 29, 2));
    i.bank_swizzle = uint8_t(bits(w1, 18, 3));
    i.target = uint8_t(bits(w1, 21, 7));
    i.target_relative = bits(w1, 28, 1) != 0;
    i.channel = uint8_t(bits(w1, 29, 2));
    i.clamp = bits(w1, 31, 1) != 0;
    i.three = bits(w1, 15, 3) != 0;                             // no instruction of three operands has a number below 4
    if (i.three) {
        i.op = uint16_t(bits(w1, 13, 5));
        i.source[2] = {uint16_t(bits(w1, 0, 9)), uint8_t(bits(w1, 10, 2)), bits(w1, 9, 1) != 0, bits(w1, 12, 1) != 0, false, 0};
        i.write = true;
    } else {
        i.op = uint16_t(bits(w1, 7, 8));
        i.source[0].absolute = bits(w1, 0, 1) != 0;
        i.source[1].absolute = bits(w1, 1, 1) != 0;
        i.update_execute = bits(w1, 2, 1) != 0;
        i.update_predicate = bits(w1, 3, 1) != 0;
        i.write = bits(w1, 4, 1) != 0;
        i.output = uint8_t(bits(w1, 5, 2));
    }
    i.info = alu_info(i.three, i.op);
    if (!i.info) return say(error, "there is no %s instruction 0x%02X", i.three ? "three-operand" : "two-operand", i.op);
    return true;
}

// An instruction goes to the vector unit of the channel it writes, unless only the scalar unit knows it or that vector unit has one already. It matters for the result: PV and
// PS are what the units gave.
static bool assign_units(Group& g, std::string* error) {
    bool taken[5] = {};
    for (Alu& i : g.instructions) {
        i.unit = i.info->unit == Unit::Scalar ? 4 : i.channel;
        if (taken[i.unit] && i.info->unit == Unit::Any) i.unit = 4;
        if (taken[i.unit]) return say(error, "two instructions of a group want unit %c", "xyzwt"[i.unit]);
        taken[i.unit] = true;
    }
    return true;
}

bool decode_alu(std::span<const uint32_t> words, uint32_t address, uint32_t count, std::vector<Group>& out, std::string* error) {
    const size_t first = size_t(address) * 2, end = first + size_t(count) * 2;
    if (end > words.size()) return say(error, "the ALU clause at %u needs %u words more than there are", address, unsigned(end - words.size()));
    size_t at = first;
    while (at < end) {
        Group g;
        for (bool last = false; !last; at += 2) {
            if (at >= end) return say(error, "the ALU clause at %u ends in the middle of a group", address);
            if (g.instructions.size() == 5) return say(error, "the ALU clause at %u has a group of more than five instructions", address);
            Alu i;
            std::string why;
            if (!decode_one(words[at], words[at + 1], i, &why)) return say(error, "the ALU clause at %u: %s", address, why.c_str());
            last = bits(words[at], 31, 1) != 0;
            g.instructions.push_back(i);
        }
        std::string why;
        if (!assign_units(g, &why)) return say(error, "the ALU clause at %u: %s", address, why.c_str());
        uint32_t literals = 0;
        for (const Alu& i : g.instructions)
            for (uint32_t s = 0; s < i.info->operands; ++s)
                if (i.source[s].select == source::LITERAL) literals = std::max(literals, i.source[s].channel + 1u);
        g.literal_count = uint8_t((literals + 1) & ~1u);
        if (at + g.literal_count > end) return say(error, "the ALU clause at %u ends before the literals of its last group", address);
        for (uint32_t n = 0; n < g.literal_count; ++n) g.literals[n] = words[at + n];
        at += g.literal_count;
        for (Alu& i : g.instructions)
            for (Operand& s : i.source)
                if (s.select == source::LITERAL) s.literal = g.literals[s.channel];
        out.push_back(std::move(g));
    }
    return true;
}

}  // namespace nue::legacy::wiiu::latte::microcode
