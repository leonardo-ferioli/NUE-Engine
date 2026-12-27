// Who reads what, over the whole program: which registers a function needs in the context when it is called, which it may leave there, and which of those somebody
// reads. The copies between locals and context follow from it (rewrite.cpp).
//
// Between functions of the program that call each other by name nothing is assumed: a register that a hand-written function returns in r11 or in CR0 arrives. A call
// through the table, to a host function or to a guest function that a pointer names, follows the calling convention (Abi), widened by what the functions of
// the program do whose address lies somewhere in it.
#pragma once
#include "passes/body.hpp"

#include <vector>

namespace nue::legacy::ppc::tool::passes {

struct Flow {
    Regs local;                 // registers that the options make locals
    bool link = false;          // stores to LR that nobody reads are left out (elide_return_lr)
    Abi abi;
    // found
    Regs arguments;             // what a function without a name may read
    Regs indirect_results;      // what is read after a call through the table, besides Abi::results
};
// The functions of the program whose address is the entry, lies in its data or its code, or is made by two instructions.
std::vector<bool> find_taken(const Unit& unit, const std::vector<Body>& bodies);
void find_flow(std::vector<Body>& bodies, Flow& flow);

// ---- of one node, after find_flow. `bodies` are all of them; `b` is the one the node is in.
struct Copies {
    Regs out;                   // locals that go to the context before the node
    Regs in;                    // and come back from it afterwards
    Regs lent;                  // registers of b's callers: the context has theirs, gets the local for the time of the call, and then theirs again
};
Copies copies_at(const std::vector<Body>& bodies, const Flow& flow, const Body& b, const Node& n);
// What is read after the node, by an instruction or by anybody else.
inline Regs live_after(const Node& n) { return n.hard_after | n.soft_after; }

}  // namespace nue::legacy::ppc::tool::passes
