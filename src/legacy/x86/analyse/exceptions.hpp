// What the console's compiler leaves in a program for exceptions: tables, and code that is recognised by what it does. exceptions.cpp says which function each place to
// resume at belongs to. The layouts have been described in public many times; the names in brackets are the compiler's:
//
//   scope table    of a function with __try, for the handler _except_handler3 of the C run time: an array of {outer level, filter, handler}, without a length
//   frame table    (FuncInfo) of a function with C++ try or objects to destroy, for __CxxFrameHandler: states with what undoes them, try blocks with their catch blocks
//   throw table    (ThrowInfo) what `throw` says of its object: its destructor, and for each type that catches it how it is copied
#pragma once
#include "recomp/unit.hpp"

namespace nue::legacy::x86::tool {

using ByteRanges = std::vector<std::pair<uint32_t, uint32_t>>;                  // [begin, end)

bool is_code(const Unit& unit, uint32_t address);                               // an instruction can begin there: nothing that is known says otherwise
bool writes(const Insn& i, ZydisRegister r);                                    // any part of the register of 32 bits

// ---- exception_tables.cpp: they are read whole or refused
struct ScopeTable {
    static constexpr uint32_t kNone = 0xFFFFFFFF;
    struct Level { uint32_t outer, filter, handler; };                          // filter 0: `handler` is a __finally block, which is called; otherwise an __except block
    uint32_t address = 0;
    std::vector<Level> levels;
};
// Goes on while what follows can be a level, and up to another table of `tables`.
bool read_scope_table(const Unit& unit, uint32_t address, const std::set<uint32_t>& tables, ScopeTable& table);

struct FrameTable {
    struct Try { uint32_t low, high, catch_high; std::vector<uint32_t> blocks; };   // states low to high are its body, those after it up to catch_high its catch blocks
    std::vector<uint32_t> actions;                                              // destructors and the like, called when a state is left
    std::vector<Try> tries;
    ByteRanges bytes;
};
bool is_frame_table(const Program& program, uint32_t address);                  // by its first word
bool read_frame_table(const Unit& unit, uint32_t address, FrameTable& table);

struct ThrowTable {
    std::vector<uint32_t> functions;
    ByteRanges bytes;
};
bool read_throw_table(const Unit& unit, uint32_t address, ThrowTable& table);

// ---- exception_code.cpp: every instruction found so far that has to do with them
struct ExceptionCode {
    std::map<uint32_t, uint32_t> setjmp_calls;                                  // a direct call of setjmp -> where it comes back, as often as longjmp wants
    std::map<uint32_t, uint32_t> scopes;                                        // the instruction that installs a frame, or calls the helper that does -> its scope table
    std::map<uint32_t, uint32_t> frames;                                        // the same for frame tables
    std::set<uint32_t> frame_tables, throw_tables;                              // all that code names, also where the frame was not recognised
    std::set<uint32_t> handlers;                                                // functions that a frame names
};
ExceptionCode find_exception_code(const Unit& unit);

}  // namespace nue::legacy::x86::tool
