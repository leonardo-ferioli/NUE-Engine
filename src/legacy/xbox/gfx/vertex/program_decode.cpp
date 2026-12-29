// Where the fields of a slot lie: facts read in emulators and assemblers; tests/legacy/xbox/gfx/test_vertex_decode.cpp compares every field with the decoder of
// third_party/nv2a_vsh_cpu.
#include "vertex/program_decode.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

constexpr uint32_t field(uint32_t word, unsigned first, unsigned count) { return word >> first & ((1u << count) - 1); }

// Two bits per component with x at the top.
constexpr std::array<uint8_t, 4> swizzle(uint32_t bits) { return {uint8_t(bits >> 6 & 3), uint8_t(bits >> 4 & 3), uint8_t(bits >> 2 & 3), uint8_t(bits & 3)}; }
// Four bits with x at the top.
constexpr uint8_t mask(uint32_t bits) { return uint8_t((bits & 8) >> 3 | (bits & 4) >> 1 | (bits & 2) << 1 | (bits & 1) << 3); }

}  // namespace

Instruction decode(uint32_t word1, uint32_t word2, uint32_t word3) {
    const uint8_t input = uint8_t(field(word1, 9, 4)), constant = uint8_t(field(word1, 13, 8));      // one of each per slot, whichever operands use them
    const auto operand = [&](uint32_t type, uint32_t temporary, uint32_t swizzle_bits, uint32_t negated) {
        Operand o;
        o.from = From(type);
        o.index = o.from == From::Temporary ? uint8_t(temporary) : o.from == From::Input ? input : o.from == From::Constant ? constant : uint8_t(0);
        o.swizzle = swizzle(swizzle_bits);
        o.negated = negated != 0;
        return o;
    };
    Instruction i;
    const uint32_t mac = field(word1, 21, 4);
    i.mac = mac <= uint32_t(Mac::Arl) ? Mac(mac) : Mac::Unknown;
    i.ilu = Ilu(field(word1, 25, 3));
    i.a = operand(field(word2, 26, 2), field(word2, 28, 4), field(word1, 0, 8), field(word1, 8, 1));
    i.b = operand(field(word2, 11, 2), field(word2, 13, 4), field(word2, 17, 8), field(word2, 25, 1));
    i.c = operand(field(word3, 28, 2), field(word2, 0, 2) << 2 | field(word3, 30, 2), field(word2, 2, 8), field(word2, 10, 1));
    i.relative = field(word3, 1, 1) != 0;
    i.last = field(word3, 0, 1) != 0;

    // ARL has the address register as its only place to write to. Beside a MAC operation the ILU's temporary is always 1.
    const uint8_t temporary = uint8_t(field(word3, 20, 4));
    if (i.reads_a() && i.mac != Mac::Arl) { i.mac_temporary = temporary; i.mac_mask = mask(field(word3, 24, 4)); }
    if (i.ilu != Ilu::Nop) { i.ilu_temporary = i.mac == Mac::Nop ? temporary : uint8_t(1); i.ilu_mask = mask(field(word3, 16, 4)); }
    i.output_from_ilu = field(word3, 2, 1) != 0;
    i.to_constant = field(word3, 11, 1) == 0;
    i.output = uint8_t(field(word3, 3, 8));
    if (i.output_from_ilu ? i.ilu != Ilu::Nop : i.reads_a() && i.mac != Mac::Arl) i.output_mask = mask(field(word3, 12, 4));
    if (!i.to_constant) i.output &= 15;
    return i;
}

std::vector<Instruction> decode_program(std::span<const uint32_t> words) {
    std::vector<Instruction> program;
    for (size_t at = 0; at + kWordsOfSlot <= words.size(); at += kWordsOfSlot) {
        program.push_back(decode(words[at], words[at + 1], words[at + 2]));
        if (program.back().last) break;
    }
    return program;
}

std::vector<uint32_t> program_words(const std::array<std::array<uint32_t, 4>, kProgramSlots>& memory, uint32_t start) {
    std::vector<uint32_t> words;
    for (uint32_t slot = start; slot < kProgramSlots; ++slot) {
        words.insert(words.end(), memory[slot].begin() + 1, memory[slot].end());
        if (memory[slot][3] & 1) return words;
    }
    // It never ends: what follows it in the memory is part of it. Empty slots do nothing, so the ones at the end need not be in the key.
    while (!words.empty() && !words[words.size() - 1] && !words[words.size() - 2] && !words[words.size() - 3]) words.resize(words.size() - kWordsOfSlot);
    return words;
}

uint32_t attributes_read(std::span<const uint32_t> words) {
    uint32_t read = 0;
    for (const Instruction& i : decode_program(words)) {
        if (i.reads_a() && i.a.from == From::Input) read |= 1u << i.a.index;
        if (i.reads_b() && i.b.from == From::Input) read |= 1u << i.b.index;
        if (i.reads_c() && i.c.from == From::Input) read |= 1u << i.c.index;
    }
    return read;
}

}  // namespace nue::legacy::xbox::gfx::vtx
