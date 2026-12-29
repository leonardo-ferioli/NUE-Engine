// A program taken apart: control flow instructions in the order of the memory, each with the clause it starts. What the words say and no more; what it means is in ../spirv.
//
//   Program p; std::string error;
//   if (!decode(words, p, &error)) ...            // "CF 3: the ALU clause at 14 needs 9 words more than there are"
//   for (const Cf& i : p.cf) ...
#pragma once
#include "shaders/microcode/isa.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::wiiu::latte::microcode {

struct Operand {
    uint16_t select = source::ZERO;                        // a register, or one of source::
    uint8_t channel = 0;
    bool relative = false, negate = false, absolute = false;
    uint32_t literal = 0;                                  // the value, when select is LITERAL
};
struct Alu {
    const AluInfo* info = nullptr;
    uint16_t op = 0;                                       // op2:: or op3::
    bool three = false;                                    // op3::
    uint8_t unit = 0;                                      // 0 to 3 vector, 4 scalar
    std::array<Operand, 3> source{};
    uint8_t target = 0, channel = 0;
    bool target_relative = false, write = false, clamp = false;
    bool update_execute = false, update_predicate = false;
    uint8_t output = 0;                                    // 1 times 2, 2 times 4, 3 half
    uint8_t index = 0;                                     // what a relative operand adds: 0 to 3 AR.x to AR.w, 4 the loop index
    uint8_t predicate = 0;                                 // 0 always, 2 where the predicate is 0, 3 where it is 1
    uint8_t bank_swizzle = 0;                              // when each operand is read: no meaning for the result
};
struct Group {                                             // what runs together: all operands are read before any result is written
    std::vector<Alu> instructions;                         // up to five, one for each unit
    std::array<uint32_t, 4> literals{};
    uint8_t literal_count = 0;                             // 0, 2 or 4
};
struct Kcache { uint8_t bank = 0, mode = 0, line = 0; };   // mode: 0 nothing, 1 the line, 2 the line and the next, 3 the same two counted from the loop index. A line is 16 registers
struct AluClause { std::array<Kcache, 2> kcache{}; bool other_constants = false; std::vector<Group> groups; };

struct VertexFetch {
    uint8_t op = 0;                                        // tex::VTX_FETCH or VTX_SEMANTIC
    uint8_t type = 0;                                      // the index is a vertex (0), an instance (1), or taken without the base offset (2)
    uint8_t buffer = 0, source = 0, source_channel = 0, mega_fetch = 0;
    bool source_relative = false, whole_quad = false;
    uint8_t target = 0;                                    // register, or semantic
    bool target_relative = false;
    std::array<uint8_t, 4> select{0, 1, 2, 3};             // 4 zero, 5 one, 7 not written
    bool format_of_buffer = false;                         // the format is in the buffer's description, not here
    uint8_t format = 0, number = 0;                        // number: 0 normalised, 1 integer, 2 scaled
    bool is_signed = false, no_zero = false;
    uint16_t offset = 0;
    uint8_t endian = 0;                                    // 1 in 16 bits, 2 in 32, 3 in 64
    bool no_stride = false, is_mega = false, other_constants = false;
};
struct TextureFetch {
    uint8_t op = 0;                                        // tex::
    uint8_t resource = 0, sampler = 0, source = 0, target = 0;
    bool source_relative = false, target_relative = false, whole_quad = false, border_fraction = false, other_constants = false;
    std::array<uint8_t, 4> select{0, 1, 2, 3};             // of the result
    std::array<uint8_t, 4> from{0, 1, 2, 3};               // of the coordinates
    int8_t bias = 0;                                       // sixteenths of a level
    uint8_t normalized = 0;                                // a bit for each coordinate
    std::array<int8_t, 3> offset{};                        // half texels
};
struct MemoryRead {                                        // tex::MEM: what programs have written
    uint8_t op = 0;                                        // 0 scratch buffer, 1 reduction buffer, 2 what MEM_EXPORT writes, 4 and 5 data that threads share
    uint8_t element = 0;                                   // words of an element - 1
    uint8_t source = 0, source_channel = 0;                // the index, when it has one
    bool indexed = false, source_relative = false, target_relative = false;
    uint8_t target = 0;
    std::array<uint8_t, 4> select{0, 1, 2, 3};             // as VertexFetch has it, and the format too
    uint8_t format = 0, number = 0, endian = 0;
    bool is_signed = false, no_zero = false;
    uint8_t burst = 1;                                     // registers in a row
    uint16_t base = 0, array_size = 0;                     // elements; the second one less than there are
};
struct FetchInstruction { bool is_vertex = false, is_memory = false; VertexFetch vertex; TextureFetch texture; MemoryRead memory; };      // neither: a texture

struct Export {
    uint8_t op = 0;                                        // mem::
    uint16_t base = 0;
    uint8_t type = 0;                                      // EXPORT: 0 pixel, 1 position, 2 parameter. Memory: 0 write, 1 write with an index, 2 read, 3 read with an index
    uint8_t source = 0, index = 0;                         // registers
    bool source_relative = false;
    uint8_t element = 0;                                   // words of an element - 1
    uint8_t burst = 1;                                     // registers in a row
    std::array<uint8_t, 4> select{0, 1, 2, 3};             // EXPORT
    uint16_t array_size = 0;                               // memory: elements - 1
    uint8_t mask = 0;                                      // memory: components
};

enum class CfKind : uint8_t { Flow, Fetch, Alu, Export };
struct Cf {
    uint32_t index = 0;                                    // its place, in units of 8 bytes: what jumps name
    CfKind kind = CfKind::Flow;
    uint8_t op = 0;                                        // cf:: (Flow and Fetch), clause:: (Alu), mem:: (Export)
    uint32_t address = 0;                                  // of the clause or of the jump, in units of 8 bytes
    uint8_t pop = 0, constant = 0, condition = 0;          // condition: 0 active, 1 never, 2 where the boolean constant is true, 3 where it is false
    uint8_t count = 0, call_count = 0;                     // count: instructions of the clause
    bool last = false, valid_pixels = false, whole_quad = false, barrier = false;
    AluClause alu;
    std::vector<FetchInstruction> fetch;
    Export exports;
};
struct Program {
    std::vector<Cf> cf;                                    // by index, which may skip numbers when a subroutine lies further on
    std::vector<uint32_t> subroutines;                     // indices that CALL names
    const Cf* at(uint32_t index) const;
};

// Reads until the end of the program, and the subroutines that it calls. A fetch shader is a subroutine: it ends with its RETURN.
bool decode(std::span<const uint32_t> words, Program& out, std::string* error);

// The parts, used by decode().
bool decode_alu(std::span<const uint32_t> words, uint32_t address, uint32_t count, std::vector<Group>& out, std::string* error);
bool decode_fetches(std::span<const uint32_t> words, uint32_t address, uint32_t count, bool vertex, std::vector<FetchInstruction>& out, std::string* error);
VertexFetch decode_vertex_fetch(const uint32_t* words);    // four words, the last without meaning
TextureFetch decode_texture_fetch(const uint32_t* words);
MemoryRead decode_memory_read(const uint32_t* words);
bool say(std::string* error, const char* format, ...);     // writes the message and gives false

}  // namespace nue::legacy::wiiu::latte::microcode
