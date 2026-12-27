// Unaligned vector accesses. The console has none: lvlx loads the bytes up to the end of a block of 16, lvrx those of the next one, and vor joins them; stvlx and stvrx
// store the two parts. Done one by one that is two loads, two shuffles and an OR; the host does it with one access. Owner: package ppc-altivec. After
// src/legacy/x360/recomp/unaligned_vectors.cpp, which finds the pairs in the text; here they are found in the guest's instructions.
//
// The two addresses must be 16 apart. That is tested by the code that is written, not here: the compiler removes the test when it can see it, and otherwise the parts are
// joined as before. What is asked here: that both parts belong together, that one comes after the other on every way through the code, and that between them nothing
// changes the registers of the addresses or, for a load, memory.
#pragma once
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {

struct VectorPair { uint32_t left = 0, right = 0; };                    // addresses of the lvlx and the lvrx

bool joined_load(const Emitter& e, uint32_t vor, VectorPair& pair);     // the vor at this address joins the two loads
bool part_of_load(const Emitter& e);                                    // the present lvlx or lvrx is one of such a pair
enum class StorePart : uint8_t { Alone, First, Second };
StorePart part_of_store(const Emitter& e, uint32_t& other);             // the present stvlx or stvrx; for a second one, where the first is

bool emit_joined_load(Emitter& e);                                       // vector_memory.cpp: writes the present vor as one load, or returns false

// The address an instruction like lvx uses, as Emitter::indexed() writes the one of the present instruction.
std::string address_of(const Emitter& e, uint32_t instruction);

}  // namespace nue::legacy::ppc::tool
