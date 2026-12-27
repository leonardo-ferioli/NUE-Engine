// What is known of bytes and addresses while a program is followed: a number, or "4A20 plus twice something". The something has a name, an index, so A that was doubled, moved to E and added to HL is still seen as
// what chooses the entry of the table at 4A20. Both users share the arithmetic: walk.hpp follows the program from where it begins, routine.hpp follows one routine with the registers of its caller as unknowns.
//
// What is said here may be wrong now and then (an interrupt changes a cell of memory, a write through an unknown address hits one): it leads to places that are looked at, never to translated code that does
// something else than the program.
#pragma once

#include "analyse/rom_view.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nue::legacy::sm83::recomp {

// The registers as opcodes number them; 6 is memory at HL. A pair is named by its first one.
namespace reg { constexpr unsigned b = 0, c = 1, d = 2, e = 3, h = 4, l = 5, a = 7; }

// ---- names of unknowns
// 1 to 8: the register of that number less one, as a routine found it. The others are made of values (kMixed) or of the place where something became unknown, times 64, plus a number for what it was.
constexpr uint32_t kEntryRegisters = 8, kMixed = 0x40000000, kJoined = 0x80000000, kFresh = 0xC0000000;
uint32_t mixed(uint32_t a, uint32_t b);
inline uint32_t place(const Location& at) { return (uint32_t(at.window) << 23 | uint32_t(at.bank & 0x1FF) << 14 | (at.address & 0x3FFFu)) << 6; }
inline uint32_t joined_at(const Location& at) { return kJoined | place(at); }      // two ways meet there
inline uint32_t fresh_at(const Location& at) { return kFresh | place(at); }        // the instruction there made it

// ---- values
// An address that a routine was given: the one behind the CALL, or a pair of registers.
enum class Base : uint8_t { none, caller, bc, de, hl };

// base + offset + scale * index
struct Expression {
    uint16_t offset = 0;
    uint8_t scale = 0;
    Base base = Base::none;
    uint32_t index = 0;
    bool number() const { return base == Base::none && scale == 0; }
    friend bool operator==(const Expression&, const Expression&) = default;
};

// A byte.
struct Value {
    enum class Kind : uint8_t { low, high, loaded, kept };         // half of `e`; the byte in memory at `e`; for a register of the mapper: what it held when the routine was entered
    Kind kind = Kind::low;
    int16_t bank = 0;                                              // of `loaded`: the bank that it is in, kUnknownBank or kCallersBank; for memory, 1 when it was read after somebody unknown may have written there
    Expression e;
    bool number() const { return kind == Kind::low && e.number(); }
    uint8_t n() const { return uint8_t(e.offset); }
    friend bool operator==(const Value&, const Value&) = default;
};
constexpr int16_t kUnknownBank = -1, kCallersBank = -2;

Value number(unsigned n);
Value some(uint32_t index);                                        // a byte of which only the name is known
Value half(const Expression& e, bool high);
Expression word(const Value& high, const Value& low);
Expression sum(const Expression& a, const Expression& b);
Expression doubled(const Expression& e);
uint32_t index_of(const Value& v);                                 // its name, when it is used as an index
uint32_t hash(const Value& v);

// ---- the machine
struct Cell { uint16_t address = 0; Value value; friend bool operator==(const Cell&, const Cell&) = default; };
struct Slot { Value high, low; bool called = false; friend bool operator==(const Slot&, const Slot&) = default; };        // called: a return address that a CALL put there

constexpr int8_t kKept = -2;                                       // of `ime`: as the routine found it
constexpr size_t kCells = 16, kSlots = 16, kSeveral = 8;           // what is remembered at most
constexpr unsigned kMapperSlot = 13, kStackSlot = 16;              // numbers for joined_at(): registers are 0 to 7, pairs 8 + Base

struct State {
    std::array<Value, 8> r;
    std::array<Value, 3> mapper;                                   // by Register
    std::vector<uint16_t> several;                                 // the banks that can be at 4000, when `mapper` does not say which: ways with different ones have met
    std::vector<Cell> cells;                                       // memory at addresses that are known, the oldest first
    std::vector<Slot> stack;                                       // the last one is on top
    int8_t carry = -1, ime = -1;                                   // 0, 1, or -1: unknown
    bool odd = false;                                              // SP points into the middle of the slot on top
    bool lost = false;                                             // SP was set, or too much was pushed: what is below `stack` is not what was there at the beginning
    bool symbolic = false;                                         // of a routine: a cell that is not in the list is as the caller left it, not unknown
    bool forgot = false;                                           // symbolic, and somebody unknown may have written to memory since
    friend bool operator==(const State&, const State&) = default;

    Expression pair(unsigned first) const { return recomp::word(r[first], r[first + 1]); }
    void set_pair(unsigned first, const Expression& e) { r[first] = half(e, true); r[first + 1] = half(e, false); }
    const Value* cell(uint16_t address) const;
    void store(uint16_t address, const Value& value);
    void push(const Slot& slot);
    // The slot on top, or one that is made up of `unknown` + 0 and 1.
    Slot pop(uint32_t unknown);
};

uint64_t hash(const State& x);
Registers registers(const State& x);
int shown_bank(const RomView& rom, const State& x, unsigned window);                    // -1: not known, or several
std::vector<uint16_t> shown_banks(const RomView& rom, const State& x);                  // at 4000
void show(const RomView& rom, State& x, const Location& at);       // makes the mapper fit to code that runs at `at`

// `into` keeps what is true on both ways. `where`: joined_at() of the place where they meet, so that the same meeting gives the same unknowns again.
void join(State& into, const State& other, uint32_t where, const RomView& rom);
// It turned out that `value`, which has a name, is n: so is everything that has the same name.
void refine(State& x, const Value value, uint8_t n);
// Behind a condition on whether `value` is n: what is known on the way where it is, and on the other. If the value is a number, one of the two is not taken with it. It is followed all the same, since a cell of memory
// may have been changed by an interrupt, but without what is known here.
void decide(State& equal, State& other, const Value value, uint8_t n, uint32_t id);
// Somebody of whom nothing is known has run and come back.
void clobber(State& x, uint32_t id);

// ---- one instruction
struct Sight { const RomView& rom; int16_t bank[2]; uint32_t fresh; };       // what a program sees while it runs one: the banks in the two windows, and fresh_at() of its place
struct Write { bool there = false, known = false; uint16_t address = 0; Value value; };

Value load(const Sight& s, const State& x, const Expression& e);
// What an instruction does to registers, flags, the stack and memory. The jump of the ones that jump, and the address that a CALL pushes, are the caller's business. `out`: what it wrote, for the ones that care about
// the mapper.
void step(const Sight& s, State& x, const isa::Instruction& i, Write* out);

}  // namespace nue::legacy::sm83::recomp
