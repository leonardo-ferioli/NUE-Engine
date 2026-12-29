// The words of a vertex program as something that can be read. A slot is four words, of which the first says nothing; in it two units work at once: MAC (moves, sums, products,
// comparisons, the address register) and ILU (reciprocals, powers, lighting). Both read before either writes.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::xbox::gfx::vtx {

enum class Mac : uint8_t { Nop, Mov, Mul, Add, Mad, Dp3, Dph, Dp4, Dst, Min, Max, Slt, Sge, Arl, Unknown };
enum class Ilu : uint8_t { Nop, Mov, Rcp, Rcc, Rsq, Exp, Log, Lit };
enum class From : uint8_t { Nothing, Temporary, Input, Constant };

struct Operand {
    From from = From::Nothing;
    uint8_t index = 0;                                              // temporary 12 is the position output
    std::array<uint8_t, 4> swizzle{0, 1, 2, 3};
    bool negated = false;
};

// A mask has bit n for component n: 1 x, 2 y, 4 z, 8 w.
struct Instruction {
    Mac mac = Mac::Nop;
    Ilu ilu = Ilu::Nop;
    Operand a, b, c;                                                // MAC: MOV and ARL read A, ADD reads A and C, MAD all three, the others A and B. ILU reads C
    bool relative = false;                                          // the constant's number grows by A0
    uint8_t mac_temporary = 0, mac_mask = 0;
    uint8_t ilu_temporary = 0, ilu_mask = 0;
    bool output_from_ilu = false, to_constant = false;              // the third place to write to: an output register or a row of the constants
    uint8_t output = 0, output_mask = 0;
    bool last = false;

    bool reads_a() const { return mac != Mac::Nop && mac != Mac::Unknown; }
    bool reads_b() const { return reads_a() && mac != Mac::Mov && mac != Mac::Add && mac != Mac::Arl; }
    bool reads_c() const { return mac == Mac::Add || mac == Mac::Mad || ilu != Ilu::Nop; }
};

constexpr uint32_t kProgramSlots = 136, kWordsOfSlot = 3;           // in a key: without the first word of each slot

Instruction decode(uint32_t word1, uint32_t word2, uint32_t word3);
std::vector<Instruction> decode_program(std::span<const uint32_t> words);       // three words per slot; ends with the slot that says it is the last

// The program that begins at `start`, three words per slot, up to its last slot or to the end of the memory.
std::vector<uint32_t> program_words(const std::array<std::array<uint32_t, 4>, kProgramSlots>& memory, uint32_t start);
uint32_t attributes_read(std::span<const uint32_t> words);          // one bit each

}  // namespace nue::legacy::xbox::gfx::vtx
