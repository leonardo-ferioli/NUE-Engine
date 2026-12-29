// The fields as Mesa's nv40_vertprog.h, PSL1GHT's rsx_vp_ucode.c and the programs of games have them.
#include "shaders/isa/vertex.hpp"

namespace nue::legacy::ps3::rsx::shaders::vertex {
namespace {

constexpr uint32_t field(uint32_t word, uint32_t low, uint32_t count) { return word >> low & ((1u << count) - 1); }

Source source(uint32_t bits, bool absolute) {         // 17 bits
    Source s;
    s.kind = Kind(field(bits, 0, 2));
    s.temp = uint8_t(field(bits, 2, 6));
    s.swizzle = {uint8_t(field(bits, 14, 2)), uint8_t(field(bits, 12, 2)), uint8_t(field(bits, 10, 2)), uint8_t(field(bits, 8, 2))};
    s.negate = field(bits, 16, 1);
    s.absolute = absolute;
    return s;
}
uint8_t mask(uint32_t bits) { return uint8_t((bits >> 3 & 1) | (bits >> 1 & 2) | (bits << 1 & 4) | (bits << 3 & 8)); }       // they come as x y z w from the top

constexpr const char* kVectorNames[kVectorOps] = {
    "NOP", "MOV", "MUL", "ADD", "MAD", "DP3", "DPH", "DP4", "DST", "MIN", "MAX", "SLT", "SGE", "ARL", "FRC", "FLR", "SEQ", "SFL", "SGT", "SLE", "SNE", "STR", "SSG", "ARR", "ARA", "TXL",
};
constexpr const char* kScalarNames[kScalarOps] = {
    "NOP", "MOV", "RCP", "RCC", "RSQ", "EXP", "LOG", "LIT", "BRA", "BRI", "CAL", "CLI", "RET", "LG2", "EX2", "SIN", "COS", "BRB", "CLB", "PSH", "POP",
};

}  // namespace

const char* name(Vector op) { return uint32_t(op) < kVectorOps ? kVectorNames[uint32_t(op)] : nullptr; }
const char* name(Scalar op) { return uint32_t(op) < kScalarOps ? kScalarNames[uint32_t(op)] : nullptr; }

Instruction decode(const Words& w) {
    Instruction in;
    in.vector = Vector(field(w[1], 22, 5));
    in.scalar = Scalar(field(w[1], 27, 5));
    in.source[0] = source(field(w[1], 0, 8) << 9 | w[2] >> 23, field(w[0], 21, 1));
    in.source[1] = source(field(w[2], 6, 17), field(w[0], 22, 1));
    in.source[2] = source(field(w[2], 0, 6) << 11 | w[3] >> 21, field(w[0], 23, 1));
    in.input = uint8_t(field(w[1], 8, 4));
    in.constant = uint16_t(field(w[1], 12, 10));
    in.input_indexed = field(w[0], 27, 1);
    in.constant_indexed = field(w[3], 1, 1);
    in.address_register = uint8_t(field(w[0], 24, 1));
    in.address_component = uint8_t(field(w[0], 0, 2));

    in.condition = uint8_t(field(w[0], 10, 3));
    in.tests = field(w[0], 13, 1);
    in.updates = field(w[0], 14, 1) || field(w[0], 29, 1);
    in.condition_swizzle = {uint8_t(field(w[0], 8, 2)), uint8_t(field(w[0], 6, 2)), uint8_t(field(w[0], 4, 2)), uint8_t(field(w[0], 2, 2))};
    in.condition_register = uint8_t(field(w[0], 25, 1));

    in.vector_temp = uint8_t(field(w[0], 15, 6));
    in.scalar_temp = uint8_t(field(w[3], 7, 6));
    in.output = uint8_t(field(w[3], 2, 5));
    in.output_from_vector = field(w[0], 30, 1);
    in.vector_mask = mask(field(w[3], 13, 4));
    in.scalar_mask = mask(field(w[3], 17, 4));
    in.saturate = field(w[0], 26, 1);
    in.end = field(w[3], 0, 1);
    in.texture = uint8_t(field(w[2], 8, 2));

    if (flow(in) != Flow::None) {                     // the address lies over the third source, and its top bit where that one's absolute value was
        in.target = uint16_t(field(w[0], 23, 1) << 9 | field(w[2], 0, 6) << 3 | w[3] >> 29);
        in.source[2] = {};
        if (in.scalar == Scalar::BRB || in.scalar == Scalar::CLB) {
            in.boolean = uint8_t(field(w[3], 23, 5));
            in.boolean_sense = field(w[3], 28, 1);
        }
    }
    return in;
}

uint32_t sources_read(Vector op) {
    switch (op) {
        case Vector::NOP: case Vector::SFL: case Vector::STR: case Vector::ARA: return 0;
        case Vector::MOV: case Vector::ARL: case Vector::FRC: case Vector::FLR: case Vector::SSG: case Vector::ARR: case Vector::TXL: return 1;
        case Vector::ADD: return 5;
        case Vector::MAD: return 7;
        default: return 3;
    }
}

bool reads_source(Scalar op) {
    switch (op) {
        case Scalar::MOV: case Scalar::RCP: case Scalar::RCC: case Scalar::RSQ: case Scalar::EXP: case Scalar::LOG: case Scalar::LIT: case Scalar::LG2: case Scalar::EX2: case Scalar::SIN:
        case Scalar::COS: return true;
        default: return false;
    }
}

Flow flow(const Instruction& in) {
    switch (in.scalar) {
        case Scalar::BRA: return Flow::ComputedJump;
        case Scalar::BRI: case Scalar::BRB: return Flow::Jump;
        case Scalar::CAL: case Scalar::CLI: case Scalar::CLB: return Flow::Call;
        case Scalar::RET: return Flow::Return;
        default: return Flow::None;
    }
}

bool is_conditional(const Instruction& in) { return in.scalar == Scalar::BRB || in.scalar == Scalar::CLB || (in.tests && in.condition != 7); }
bool never_taken(const Instruction& in) { return in.scalar != Scalar::BRB && in.scalar != Scalar::CLB && in.tests && in.condition == 0; }

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
