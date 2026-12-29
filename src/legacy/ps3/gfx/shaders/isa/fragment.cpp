// The fields as Mesa's nvfx_shader.h, PSL1GHT's rsx_fp_ucode.c and the programs of games have them.
#include "shaders/isa/fragment.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ps3::rsx::shaders::fragment {
namespace {

constexpr uint32_t field(uint32_t word, uint32_t low, uint32_t count) { return word >> low & ((1u << count) - 1); }
Swizzle swizzle(uint32_t bits) { return {uint8_t(bits & 3), uint8_t(bits >> 2 & 3), uint8_t(bits >> 4 & 3), uint8_t(bits >> 6 & 3)}; }

Source source(uint32_t word, bool absolute, uint32_t precision) {        // its low 18 bits
    Source s;
    s.kind = Kind(field(word, 0, 2));
    s.index = uint8_t(field(word, 2, 6));
    s.half = field(word, 8, 1);
    s.swizzle = swizzle(field(word, 9, 8));
    s.negate = field(word, 17, 1);
    s.absolute = absolute;
    s.precision = uint8_t(precision);
    return s;
}

struct Entry { const char* name; uint8_t sources; };                     // sources: bit n for source n
constexpr Entry kOps[] = {
    {"NOP", 0}, {"MOV", 1}, {"MUL", 3}, {"ADD", 3}, {"MAD", 7}, {"DP3", 3}, {"DP4", 3}, {"DST", 3}, {"MIN", 3}, {"MAX", 3}, {"SLT", 3}, {"SGE", 3}, {"SLE", 3}, {"SGT", 3}, {"SNE", 3},
    {"SEQ", 3}, {"FRC", 1}, {"FLR", 1}, {"KIL", 0}, {"PK4", 1}, {"UP4", 1}, {"DDX", 1}, {"DDY", 1}, {"TEX", 1}, {"TXP", 1}, {"TXD", 7}, {"RCP", 1}, {"RSQ", 1}, {"EX2", 1}, {"LG2", 1},
    {"LIT", 1}, {"LRP", 7}, {"STR", 0}, {"SFL", 0}, {"COS", 1}, {"SIN", 1}, {"PK2", 1}, {"UP2", 1}, {"POW", 3}, {"PKB", 1}, {"UPB", 1}, {"PK16", 1}, {"UP16", 1}, {"BEM", 7}, {"PKG", 1},
    {"UPG", 1}, {"DP2A", 7}, {"TXL", 3}, {nullptr, 0}, {"TXB", 3}, {nullptr, 0}, {"TEXBEM", 7}, {"TXPBEM", 7}, {"BEMLUM", 7}, {"RFL", 3}, {"TIMESWTEX", 7}, {"DP2", 3}, {"NRM", 1},
    {"DIV", 3}, {"DIVSQ", 3}, {"LIF", 1}, {"FENCT", 0}, {"FENCB", 0}, {nullptr, 0}, {"BRK", 0}, {"CAL", 0}, {"IFE", 0}, {"LOOP", 0}, {"REP", 0}, {"RET", 0},
};
static_assert(std::size(kOps) == 0x46);
const Entry* entry(Op op) { return uint8_t(op) < std::size(kOps) ? &kOps[uint8_t(op)] : nullptr; }
constexpr uint32_t kMostSlots = 16384;                                   // more is no program

}  // namespace

const char* name(Op op) { const Entry* e = entry(op); return e ? e->name : nullptr; }
uint32_t sources_read(Op op) { const Entry* e = entry(op); return e ? e->sources : 0; }

bool is_texture(Op op) {
    switch (op) {
        case Op::TEX: case Op::TXP: case Op::TXD: case Op::TXL: case Op::TXB: case Op::TEXBEM: case Op::TXPBEM: return true;
        default: return false;
    }
}
bool is_pack(Op op) { return op == Op::PK2 || op == Op::PK4 || op == Op::PK16 || op == Op::PKB || op == Op::PKG; }
bool is_unpack(Op op) { return op == Op::UP2 || op == Op::UP4 || op == Op::UP16 || op == Op::UPB || op == Op::UPG; }

Instruction decode(const Words& w) {
    Instruction in;
    in.op = Op(field(w[0], 24, 6) | field(w[2], 31, 1) << 6);
    in.end = field(w[0], 0, 1);
    in.destination = uint8_t(field(w[0], 1, 6));
    in.destination_half = field(w[0], 7, 1);
    in.sets_condition = field(w[0], 8, 1);
    in.mask = uint8_t(field(w[0], 9, 4));
    in.input = uint8_t(field(w[0], 13, 4));
    in.texture = uint8_t(field(w[0], 17, 4));
    in.expands = field(w[0], 21, 1);
    in.precision = Precision(field(w[0], 22, 2));
    in.no_destination = field(w[0], 30, 1);
    in.saturate = field(w[0], 31, 1);

    in.condition = uint8_t(field(w[1], 18, 3));
    in.condition_swizzle = swizzle(field(w[1], 21, 8));
    in.condition_written = uint8_t(field(w[1], 30, 1));
    in.condition_tested = uint8_t(field(w[1], 31, 1));

    if (is_flow(in.op)) {                                                // the second and third word hold where it goes, in words from the program's beginning
        in.else_slot = field(w[2], 0, 31) >> 2;
        in.end_slot = w[3] >> 2;
        in.count = uint8_t(field(w[2], 2, 8));
        in.initial = uint8_t(field(w[2], 10, 8));
        in.increment = int8_t(field(w[2], 19, 8));
        return in;
    }
    in.source[0] = source(w[1], field(w[1], 29, 1), field(w[2], 19, 3));
    in.source[1] = source(w[2], field(w[2], 18, 1), field(w[2], 22, 3));
    in.source[2] = source(w[3], field(w[3], 18, 1), field(w[2], 25, 3));
    in.scale = uint8_t(field(w[2], 28, 3));
    in.displacement = int32_t(field(w[3], 19, 11) << 21) >> 21;
    in.indexed = field(w[3], 30, 1);
    in.no_perspective = field(w[3], 31, 1);
    return in;
}

bool walk(const ReadSlot& read, std::vector<Instruction>& program, std::string& error) {
    program.clear();
    uint32_t needed = 0;                                                 // slots that something leads to
    bool ended = false;
    Words words;
    for (uint32_t at = 0; at < kMostSlots;) {
        if (!read(at, words)) { error = "the program has no end: its memory ends after " + std::to_string(at) + " slots"; return false; }
        Instruction in = decode(words);
        in.slot = at++;
        if (has_constant(in)) {
            if (!read(at, words)) { error = "the constant of slot " + std::to_string(in.slot) + " lies behind the memory"; return false; }
            in.constant_slot = at++;
        }
        if (in.op == Op::CAL) needed = std::max(needed, in.else_slot + 1);
        if (in.op == Op::IFE) needed = std::max({needed, in.else_slot, in.end_slot});
        if (in.op == Op::LOOP || in.op == Op::REP) needed = std::max(needed, in.end_slot);
        const bool stops = in.end || (in.op == Op::RET && !is_conditional(in));
        ended |= in.end;
        program.push_back(in);
        if (ended && stops && at >= needed) return true;
    }
    error = "the program has no end within " + std::to_string(kMostSlots) + " slots";
    return false;
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
