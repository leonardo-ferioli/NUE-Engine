// Code in memory: what [[ram_code]] and the traces give, and the routine that starts a transfer to object memory, which nearly every program copies to high memory and which is known by its shape in the ROM.
//
// Such code runs only while its bytes are there. It is cut into pieces that are compared as a whole: small ones, so that one routine does not have to wait for another that is gone, and never over an address where other
// memory begins, whose bank can change by itself. A function compares its own bytes again after each write that may have hit them, and an operand that the program changes is read when the instruction runs.
#pragma once

#include "emit/output.hpp"

namespace nue::legacy::sm83::recomp {

struct RamPiece {
    uint16_t address = 0;                          // 0: it can stand anywhere. `code` and its instructions count from 0 then
    std::vector<uint8_t> bytes, mask;              // as RamBlock has them; bytes that are not compared are 0
    uint16_t wram_bank = 0;
    std::map<uint16_t, isa::Instruction> code;     // by the offset of the opcode
    std::string from;                              // where in the ROM it was recognised, for people
};

struct RamLimits { unsigned instructions = 1500; };                // of one function

// ram_pieces.cpp: [[ram_code]] and traces, in the order of program.hpp. `across`: addresses of instructions that lie across two kinds of memory and are in no piece.
std::vector<RamPiece> ram_pieces(const Config& config, const Analysis& analysis, std::set<uint16_t>* across = nullptr, const RamLimits& limits = {});

// ram_transfer.cpp: the transfer routines of a ROM, the longest piece first. Each is there once for each of its instructions, from that one to the end: a piece that stands anywhere is entered at its first byte, and an
// interrupt or the end of a frame can come behind any of them.
std::vector<RamPiece> transfer_pieces(const std::vector<uint8_t>& rom);

// ram_function.cpp: `block` is how the function calls its own RamBlock.
std::string ram_function(const RamPiece& piece, const std::string& name, const std::string& block);

// ram.cpp: the file. `start` is what every generated file begins with.
RamFile ram_file(const Config& config, const Analysis& analysis, const std::string& start);

}  // namespace nue::legacy::sm83::recomp
