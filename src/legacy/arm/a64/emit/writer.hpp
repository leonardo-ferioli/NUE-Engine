// The text of one 64-bit function. Every group of instructions has a file and one function `bool emit_<group>(Writer&, const Insn&)` that appends the statements for an
// instruction of its group and says so, or answers false. function.cpp puts labels, comments and the way in and out around them.
//
// In the text `c` is the context (nue_legacy/arm/a64/code.h). A statement never leaves a name behind: what needs one is a block of its own, so that a goto never crosses
// an initialization. README.md in this folder describes the text as a whole.
#pragma once
#include "a64/analyse/function.hpp"

#include <array>

namespace nue::legacy::arm::tool::a64 {

// What is worked out once for a module: where its loader writes addresses.
class Facts {
public:
    explicit Facts(const Program& program);
    // The bytes at a place of the image are the ones in the file for as long as the guest runs: in a segment that nobody writes, and no relocation or import touches them.
    bool fixed(const Image& image, int64_t place, uint32_t bytes) const;
private:
    std::vector<uint64_t> words_;                       // sorted: each 8 bytes long
};

// What a general register holds for certain at a point of the text: a number, or a place of the image (from its start). adrp and movz begin such a value and the
// instructions after them go on from it, up to the next label or call.
struct Known {
    enum Kind : uint8_t { Nothing, Number, Place } kind = Nothing;
    uint64_t value = 0;
};
// An address of memory: its expression, and the place of the image when that is known.
struct Address {
    std::string text;
    int64_t place = kNoTarget;
};

struct Writer {
    Unit& unit;
    const Image& image;
    const Analysis& analysis;
    const CodeFunction& function;
    std::string text;
    const Facts* facts = nullptr;                       // null: no load becomes a number
    std::array<Known, 32> known{};                      // of x0 to x30, and of sp at 31
    bool guarded = false;                               // the text stands in a try block, which a tail call has to leave first
    std::set<uint32_t> tails{};                         // the functions that a guarded text leaves for
    bool jumps = false;                                 // a guarded text leaves for an address

    template <class... A> void line(fmt::format_string<A...> format, A&&... a) { text += "        "; text += fmt::format(format, std::forward<A>(a)...); text += '\n'; }

    // ---- registers as expressions. 31 is the zero register or the stack pointer: the instruction's form decides, so there are two of each
    std::string x(uint32_t n) const { return n == 31 ? "uint64_t(0)" : fmt::format("c.x[{}]", n); }
    std::string w(uint32_t n) const { return n == 31 ? "uint32_t(0)" : fmt::format("uint32_t(c.x[{}])", n); }
    std::string r(bool wide, uint32_t n) const { return wide ? x(n) : w(n); }
    std::string r_sp(bool wide, uint32_t n) const { return wide ? fmt::format("c.x[{}]", n) : fmt::format("uint32_t(c.x[{}])", n); }
    // Writes a register: a W form clears the upper half, register 31 as a destination is nothing (or sp in the forms that say so).
    void set(bool wide, uint32_t n, const std::string& value) { if (n == 31) line("(void)({});", value); else set_sp(wide, n, value); }
    void set_sp(bool wide, uint32_t n, const std::string& value) { known[n] = {}; line("c.x[{}] = {};", n, wide ? value : "uint32_t(" + value + ")"); }
    // The same with a value that is known: the text is the number or the address itself.
    void set(bool wide, uint32_t n, const Known& value) { if (n != 31) set_sp(wide, n, value); }
    void set_sp(bool wide, uint32_t n, const Known& value);
    std::string shifted(bool wide, uint32_t n, uint32_t type, uint32_t amount) const;            // lsl, lsr, asr, ror of a register operand
    std::string extended(uint32_t n, uint32_t option, uint32_t shift) const;                    // uxtb to sxtx, as a 64-bit value
    std::string condition(uint32_t cond) const;

    // ---- what registers are known to hold (values.cpp)
    Known value(uint32_t n) const { return n == 31 ? Known{Known::Number, 0} : known[n]; }      // of an operand in which 31 is the zero register
    void forget() { known = {}; }                                                                // after everything that lets somebody else write registers
    void forget_named();                                                                         // every register whose name stands in `text`: for emitters that do not use set()
    static Known sum(const Known& a, const Known& b, bool minus);                                // Nothing when it is neither a number nor a place
    Address address(uint32_t base, int64_t offset) const;                                        // base register (31 is sp) and offset
    Address address_of(int64_t place) const { return {image_address(place), place}; }
    bool constant(const Address& a, uint32_t bytes, uint64_t (&out)[2]) const;                   // what a load there reads, when that is the same for ever

    // ---- places
    std::string image_address(int64_t offset) const { return fmt::format("A64_IMAGE({}, 0x{:X}ull)", unit.program.name, uint64_t(offset)); }
    std::string label(uint32_t offset) const { return fmt::format("L_{:X}", offset); }
    void go_to(int64_t target);                                                                  // a goto inside the function, or a tail call
    void jump(const std::string& target);                                                        // to an address that is known when the guest runs
    bool stub_slot(int64_t offset, uint64_t& slot) const;                                        // of a stub that the analysis named: the pointer it goes through

    void unimplemented(const Insn& i);
    void refuse(const Insn& i, std::string_view why);                                            // an instruction whose result the manual leaves open: a problem that says so
};

bool emit_integer(Writer& w, const Insn& i);            // integer.cpp: immediate and register data processing, crc32
bool emit_memory(Writer& w, const Insn& i);             // memory.cpp: loads and stores of general and vector registers, pairs, literals, prfm
bool emit_atomic(Writer& w, const Insn& i);             // atomic.cpp: exclusives, ordered accesses, the atomics of ARMv8.1
bool emit_flow(Writer& w, const Insn& i);               // flow.cpp: branches, calls, returns
bool emit_system(Writer& w, const Insn& i);             // system.cpp: svc, brk, hints, barriers, system registers, cache maintenance
bool emit_float(Writer& w, const Insn& i);              // float.cpp: scalar floating point
bool emit_simd(Writer& w, const Insn& i);               // simd.cpp and simd_*.cpp: Advanced SIMD, crypto, the structure loads and stores

// function.cpp: the whole function. Its text goes to unit.code, its entry to unit.entries, its resume points to unit.resumes. Without `facts` loads stay loads.
void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const Facts* facts = nullptr);

}  // namespace nue::legacy::arm::tool::a64
