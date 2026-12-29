// One fragment instruction of the RSX: four words, and four more for the constant that one of its sources may be. In memory a word is big-endian with its two halves
// exchanged; here words are as the instruction numbers its bits.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::ps3::rsx::shaders::fragment {

using Words = std::array<uint32_t, 4>;
using Swizzle = std::array<uint8_t, 4>;

enum class Op : uint8_t {
    NOP = 0x00, MOV = 0x01, MUL = 0x02, ADD = 0x03, MAD = 0x04, DP3 = 0x05, DP4 = 0x06, DST = 0x07, MIN = 0x08, MAX = 0x09, SLT = 0x0A, SGE = 0x0B, SLE = 0x0C, SGT = 0x0D, SNE = 0x0E,
    SEQ = 0x0F, FRC = 0x10, FLR = 0x11, KIL = 0x12, PK4 = 0x13, UP4 = 0x14, DDX = 0x15, DDY = 0x16, TEX = 0x17, TXP = 0x18, TXD = 0x19, RCP = 0x1A, RSQ = 0x1B, EX2 = 0x1C, LG2 = 0x1D,
    LIT = 0x1E, LRP = 0x1F, STR = 0x20, SFL = 0x21, COS = 0x22, SIN = 0x23, PK2 = 0x24, UP2 = 0x25, POW = 0x26, PKB = 0x27, UPB = 0x28, PK16 = 0x29, UP16 = 0x2A, BEM = 0x2B, PKG = 0x2C,
    UPG = 0x2D, DP2A = 0x2E, TXL = 0x2F, TXB = 0x31, TEXBEM = 0x33, TXPBEM = 0x34, BEMLUM = 0x35, RFL = 0x36, TIMESWTEX = 0x37, DP2 = 0x38, NRM = 0x39, DIV = 0x3A, DIVSQ = 0x3B, LIF = 0x3C,
    FENCT = 0x3D, FENCB = 0x3E, BRK = 0x40, CAL = 0x41, IFE = 0x42, LOOP = 0x43, REP = 0x44, RET = 0x45,
};
const char* name(Op op);                              // null: there is none with this number
inline bool is_flow(Op op) { return uint8_t(op) & 0x40; }
bool is_texture(Op op);
bool is_pack(Op op);                                  // the result is 32 bits, not a number; the other way round:
bool is_unpack(Op op);                                // the source is
uint32_t sources_read(Op op);                         // bit n: source n

enum class Kind : uint8_t { Temp, Input, Constant, None };
enum class Precision : uint8_t { Real, Half, Fixed12, Fixed9, Saturate };
struct Source {
    Kind kind = Kind::Temp;
    uint8_t index = 0;                                // of a temporary
    bool half = false;
    Swizzle swizzle{0, 1, 2, 3};
    bool negate = false, absolute = false;
    uint8_t precision = 0;                            // Precision; 5 does nothing, 6 and 7 have not been seen
};

inline constexpr uint32_t kNone = 0xffffffff;
struct Instruction {
    Op op = Op::NOP;
    bool end = false, no_destination = false, destination_half = false, saturate = false, sets_condition = false, expands = false;
    uint8_t destination = 0, mask = 0;                // bit 0: x
    uint8_t input = 0, texture = 0, scale = 0;
    Precision precision = Precision::Real;
    std::array<Source, 3> source;

    uint8_t condition = 7;                            // bits: less, equal, greater
    Swizzle condition_swizzle{0, 1, 2, 3};
    uint8_t condition_written = 0, condition_tested = 0;

    bool indexed = false, no_perspective = false;     // the input is a coordinate chosen by the loop counter; it is not divided by the interpolated 1/w
    int32_t displacement = 0;

    uint32_t else_slot = 0, end_slot = 0;             // IFE; the latter also of LOOP and REP. CAL: else_slot is the target
    uint8_t count = 0, initial = 0;                   // LOOP, REP
    int8_t increment = 0;

    uint32_t slot = 0;                                // where it lies, in units of 16 bytes
    uint32_t constant_slot = kNone;
};
Instruction decode(const Words& words);
inline bool has_constant(const Instruction& in) {     // an unused source that says "constant" brings one along too
    return !is_flow(in.op) && (in.source[0].kind == Kind::Constant || in.source[1].kind == Kind::Constant || in.source[2].kind == Kind::Constant);
}
inline bool is_conditional(const Instruction& in) { return in.condition != 7; }

inline uint32_t read_word(const uint8_t* p) { return uint32_t(p[2]) << 24 | uint32_t(p[3]) << 16 | uint32_t(p[0]) << 8 | p[1]; }        // the halves exchanged
inline Words read_slot(const uint8_t* p) { return {read_word(p), read_word(p + 4), read_word(p + 8), read_word(p + 12)}; }

// The instructions of a program in the order in which they lie. `read` gives the words of a slot, or false behind the memory.
//
// A program ends at its first end bit, unless a call or a branch leads further: then what lies there belongs to it as well, up to the next end bit or return without a
// condition. False: `error` says why.
using ReadSlot = std::function<bool(uint32_t slot, Words& to)>;
bool walk(const ReadSlot& read, std::vector<Instruction>& program, std::string& error);

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
