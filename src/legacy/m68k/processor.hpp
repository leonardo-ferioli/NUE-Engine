// The processor inside: its registers, its way to the bus, and what all its instructions are made of. Each group of instructions has a file; decode.cpp finds the one for a word.
//
// Time is counted where it passes: an access is 4 clocks, `idle` is the rest. The 68000 reads two words ahead, so an instruction pays for as many words read as it has, and a jump for the two that it reads where it
// goes; here a word is read when it is used, an instruction pays for its own words, and a jump for one word more (`jump`). The sums are the same, those of the manual's tables.
#pragma once

#include "nue_legacy/m68k/m68k.hpp"

namespace nue::legacy::m68k {

// The status register. The lower byte is the condition codes.
enum : uint16_t { kC = 0x01, kV = 0x02, kZ = 0x04, kN = 0x08, kX = 0x10, kConditions = 0x1F, kInterruptMask = 0x0700, kSupervisor = 0x2000, kTrace = 0x8000, kStatusBits = 0xA71F };

enum Vector : unsigned { kAddressError = 3, kIllegal = 4, kDivideByZero = 5, kCheck = 6, kOverflow = 7, kPrivilege = 8, kTraced = 9, kLineA = 10, kLineF = 11, kInterrupts = 24, kTraps = 32 };

// The effective addresses: the mode of an instruction, and for mode 7 the register field after it. From 12 on there is nothing.
enum Mode : unsigned { kData, kAddress, kIndirect, kAfter, kBefore, kDisplaced, kIndexed, kShort, kLong, kCounterDisplaced, kCounterIndexed, kImmediate };
constexpr unsigned mode_of(unsigned mode, unsigned reg) { return mode < 7 ? mode : 7 + reg; }
constexpr unsigned mode_of(unsigned op) { return mode_of(op >> 3 & 7, op & 7); }

// Which of them an instruction takes: a bit for each mode, with the manual's names.
enum : unsigned { kAll = 0xFFF, kDataModes = 0xFFD, kAlterable = 0x1FD, kMemoryAlterable = 0x1FC, kControl = 0x7E4, kMovemTo = 0x1F4, kMovemFrom = 0x7EC };
constexpr bool allowed(unsigned modes, unsigned mode) { return (modes >> mode & 1) != 0; }

// Sizes are 1, 2 and 4 bytes.
constexpr uint32_t mask(unsigned size) { return 0xFFFFFFFFu >> (32 - 8 * size); }
constexpr uint32_t top(unsigned size) { return 1u << (8 * size - 1); }
constexpr uint32_t extend(uint32_t value, unsigned size) { return ((value & mask(size)) ^ top(size)) - top(size); }
constexpr unsigned size_of(unsigned op) { return (op >> 6 & 3) == 3 ? 0 : 1u << (op >> 6 & 3); }                   // bits 7 and 6 of most instructions; 0: it is another instruction

// An access of 16 bits at an odd address. It ends the instruction where it is, and the processor goes through the vector of the address error. `pc` is what the chip stacks: how far it had read ahead.
struct AddressFault { uint32_t address, pc; bool read, program; };

enum class Operation { either, both, exclusive, add, subtract, compare };                // or, and, eor, add, sub, cmp

class Processor {
public:
    explicit Processor(Bus& bus) : bus_(bus) {}

    // run.cpp
    void reset();
    int run(int clocks);
    void end_run() { leave_ = true; }
    int clocks() const { return clocks_; }
    void set_interrupt(unsigned level);
    State state() const { return state_; }
    Registers registers() const;
    void set_registers(const Registers& registers);

private:
    void step();
    void interrupt();
    void start_again();
    template <class Work> void guarded(Work&& work);
    void complain(bool& told, const char* what);

    // exceptions.cpp. `idle`: the clocks that are not accesses.
    void exception(unsigned vector, int idle, uint32_t pc, unsigned level = 0);
    void refuse(unsigned vector);                                  // the instruction is not carried out: illegal, or not for the user
    void illegal() { refuse(kIllegal); }
    bool privileged();                                             // false: refused
    void address_error(const AddressFault& fault);

    // decode.cpp
    void execute(unsigned op);
    void line_4(unsigned op);
    void line_4e(unsigned op);

    // move.cpp
    void move(unsigned op, unsigned size);
    void move_long_fault(uint32_t value, unsigned from, unsigned to, uint16_t before);
    void movem_to_memory(unsigned op);
    void movem_from_memory(unsigned op);
    void movep(unsigned op);
    void load_address(unsigned op);
    void push_address(unsigned op);
    void link(unsigned reg);
    void unlink(unsigned reg);
    void exchange(unsigned op);
    void swap(unsigned reg);
    void extend_register(unsigned op);
    void move_from_sr(unsigned op);
    void move_to_status(unsigned op, bool all);

    // arithmetic.cpp
    uint32_t compute(Operation what, uint32_t a, uint32_t b, unsigned size);
    uint32_t add(uint32_t a, uint32_t b, unsigned size, unsigned carry = 0);
    uint32_t subtract(uint32_t a, uint32_t b, unsigned size, unsigned borrow = 0);
    void compare(uint32_t a, uint32_t b, unsigned size);
    void binary(unsigned op, unsigned size, Operation what);
    void immediate(unsigned op);
    void immediate_to_status(unsigned size, Operation what);
    void quick(unsigned op, unsigned size);
    void to_address(unsigned op, Operation what);
    void extended(unsigned op, unsigned size, Operation what);
    void compare_memory(unsigned op, unsigned size);
    void unary(unsigned op, unsigned size);
    void test(unsigned op, unsigned size);
    uint32_t before(unsigned reg, unsigned size);

    // decimal.cpp
    uint32_t add_decimal(uint32_t a, uint32_t b);
    uint32_t subtract_decimal(uint32_t a, uint32_t b);
    void decimal(unsigned op, bool adds);
    void negate_decimal(unsigned op);

    // multiply.cpp
    void multiply(unsigned op);
    void divide(unsigned op);
    void divide_unsigned(uint32_t& destination, uint32_t divisor);
    void divide_signed(uint32_t& destination, uint32_t divisor);

    // bits.cpp
    void bit(unsigned op, bool counted);
    void test_and_set(unsigned op);
    void shift(unsigned op);
    uint32_t shift(unsigned what, bool left, uint32_t value, unsigned size, unsigned count);

    // control.cpp
    bool condition(unsigned op) const;                             // bits 11 to 8
    void branch(unsigned op);
    void count_and_branch(unsigned op);
    void set_byte(unsigned op);
    void go(unsigned op, bool back);                               // jmp, jsr
    void return_from(bool status, bool all);                       // rts, rtr, rte
    void check(unsigned op);
    void stop();
    void reset_devices();

    // ---- the bus
    void idle(int clocks) { clocks_ += clocks; }
    void aligned(uint32_t address, bool read) const { if (address & 1) throw AddressFault{address, pc_ + uint32_t(ahead_), read, read && program_}; }
    uint8_t read8(uint32_t address) { clocks_ += 4; return bus_.read8(address & kBusAddress); }
    uint16_t read16(uint32_t address) { clocks_ += 4; aligned(address, true); return bus_.read16(address & kBusAddress); }
    uint32_t read32(uint32_t address) { const uint32_t high = read16(address); return high << 16 | read16(address + 2); }
    void write8(uint32_t address, uint32_t value) { clocks_ += 4; bus_.write8(address & kBusAddress, uint8_t(value)); }
    void write16(uint32_t address, uint32_t value) { clocks_ += 4; aligned(address, false); bus_.write16(address & kBusAddress, uint16_t(value)); }
    void write32(uint32_t address, uint32_t value) { write16(address, value >> 16); write16(address + 2, value); }
    void write32_low_first(uint32_t address, uint32_t value) { write16(address + 2, value); write16(address, value >> 16); }

    uint32_t read(uint32_t address, unsigned size) { return size == 1 ? read8(address) : size == 2 ? read16(address) : read32(address); }
    void write(uint32_t address, uint32_t value, unsigned size) { if (size == 1) write8(address, value); else if (size == 2) write16(address, value); else write32(address, value); }
    void write_back(uint32_t address, uint32_t value, unsigned size) { if (size == 4) write32_low_first(address, value); else write(address, value, size); }

    uint32_t fetch() { clocks_ += 4; const uint32_t word = bus_.read16(pc_ & kBusAddress); pc_ += 2; return word; }                 // pc_ is even: whatever sets it looks
    uint32_t fetch32() { const uint32_t high = fetch(); return high << 16 | fetch(); }
    uint32_t fetch_immediate(unsigned size) { return size == 4 ? fetch32() : fetch() & mask(size); }
    void push32(uint32_t value) { a_[7] -= 4; write32(a_[7], value); }
    void jump(uint32_t target, uint32_t stacked);                  // exceptions.cpp. `stacked`: the program counter in the frame when `target` is odd

    // ---- effective addresses, address.cpp
    static uint32_t step_of(unsigned reg, unsigned size) { return size == 1 && reg == 7 ? 2 : size; }                               // the stack pointer stays even
    uint32_t indexed(uint32_t base);
    uint32_t address(unsigned mode, unsigned reg, unsigned size);                                                                    // from kIndirect to kCounterIndexed; moves the register of kAfter and kBefore
    uint32_t source(unsigned mode, unsigned reg, unsigned size);                                                                     // any mode: the operand

    // ---- registers
    void set_d(unsigned reg, uint32_t value, unsigned size) { d_[reg] = (d_[reg] & ~mask(size)) | (value & mask(size)); }
    void set_sr(uint32_t value);                                   // changes the stack pointer with the S bit
    void set_flags(unsigned which, unsigned value) { sr_ = uint16_t((sr_ & ~which) | (value & which)); }
    unsigned x() const { return sr_ >> 4 & 1; }
    static unsigned nz(uint32_t value, unsigned size) { return (value & top(size) ? kN : 0u) | (value & mask(size) ? 0u : kZ); }
    void logic(uint32_t value, unsigned size) { set_flags(kN | kZ | kV | kC, nz(value, size)); }                                      // what a move or a logical instruction leaves

    static constexpr uint32_t kBusAddress = 0xFFFFFF;

    Bus& bus_;
    uint32_t d_[8] = {}, a_[8] = {};
    uint32_t pc_ = 0, other_stack_ = 0;                            // the stack pointer that is not a_[7]
    uint16_t sr_ = kSupervisor | kInterruptMask;
    uint16_t opcode_ = 0;
    uint32_t start_ = 0;                                           // where the instruction is
    int ahead_ = 0;                                                // from pc_ to what an address error stacks
    bool program_ = false;                                         // the operand is read relative to the program counter: an address error says so
    bool entering_ = false;                                        // an exception is being entered: an address error says so, too

    State state_ = State::halted;
    bool trace_ = false;                                           // the instruction that has run was to be traced
    unsigned level_ = 0;
    bool seven_ = false;                                           // level 7 has come and nobody has answered
    int clocks_ = 0, owed_ = 0;
    bool running_ = false, leave_ = false, start_again_ = false;
    bool told_illegal_ = false, told_address_ = false, told_halt_ = false;
};

}  // namespace nue::legacy::m68k
