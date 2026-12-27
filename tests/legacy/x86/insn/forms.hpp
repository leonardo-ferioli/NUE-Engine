// The cases of a suite, on the side of the driver. An instruction is given as bytes; what its registers and its memory have to hold, which flags count afterwards and
// how its result is compared follows from what Zydis says of it (describe.cpp). Programs of several instructions say it themselves (sequences.cpp).
#pragma once
#include "record.hpp"

#include "analyse/decode.hpp"

#include <initializer_list>
#include <set>
#include <string>
#include <vector>

namespace insn {
using nue::legacy::x86::tool::Insn;
using nue::legacy::x86::tool::is_immediate;
using nue::legacy::x86::tool::is_memory;
using nue::legacy::x86::tool::is_register;

using Bytes = std::vector<uint8_t>;
Bytes operator+(Bytes a, const Bytes& b);
Bytes word_bytes(uint32_t v);

enum class Suite { Integer, String, X87, Mmx, Sse, Sequences, None };

struct Inner { uint32_t offset, size; };                                // a function that the case calls
struct Form {
    Bytes bytes;                                                        // what is tested, then nop, ret. Functions it calls stand behind that
    uint32_t exit = 0;                                                  // where the nop is: an oracle jumps away there, and 5 bytes are free for it
    std::vector<Inner> functions;
    Case how;
};

// One instruction at address 0; not valid when the bytes are none, or more than one.
Insn decode(const Bytes& bytes);
Insn first(Bytes bytes);                                                // the one that these bytes begin with, whatever follows
std::string text_of(const Bytes& bytes);                                // every instruction, with "; " between
// What to put into the registers and how to compare. False: the instruction is not for the oracle, or this form of it would write anywhere.
bool describe(const Insn& i, Case& how);
Suite suite_of(const Insn& i);

class Forms {
public:
    Suite suite;
    std::vector<Form> all;

    explicit Forms(Suite s) : suite(s) {}
    bool add(const Bytes& bytes);                                       // one instruction, if it belongs to the suite
    void add(const Bytes& bytes, const Case& how);                      // a program that ends at its end
    void add(const Bytes& bytes, uint32_t exit, const Case& how, std::vector<Inner> functions);

private:
    std::set<Bytes> seen_;
};

// sweep.cpp: every opcode with every prefix that changes it, with registers, with each shape of memory operand, with immediates where something happens
void sweep(Forms& forms);
// extra.cpp: what a sweep over opcodes does not reach: 16-bit addresses, prefixes that change nothing, fs, rep
void add_extra(Forms& forms);
// sequences.cpp, control.cpp, x87_sequences.cpp, media_sequences.cpp
void add_conditions(Forms& forms);
void add_flag_chains(Forms& forms);
void add_control(Forms& forms);
void add_x87_sequences(Forms& forms);
void add_media_sequences(Forms& forms);

// ---- memory operands as bytes: mod, r/m, SIB, displacement. Shape 0 to kShapes - 1; `reg` is the middle field
struct Shape { uint8_t mod, rm; int sib; uint32_t displacement; };
extern const Shape kShapeList[];
extern const int kShapes;
Bytes memory_form(int shape, unsigned reg);

}  // namespace insn
