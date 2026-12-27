// What the three programs of these tests agree on: the driver, which writes the cases; the oracle, a 32-bit program without a C library, which runs their bytes on the
// processor; and the test, which runs what the recompiler made of them. So only fixed layouts, integers and <stdint.h>.
//
//   <suite>.vec        Header, Case[cases], the code as it stands at kCode
//   <suite>.expected   Answers, then for each case each run: a word (changes of the state | changes of memory << 16), and for each change two words, where and what
#pragma once
#include <stdint.h>

namespace insn {

// The same addresses in the guest and in the oracle's process, because instructions name them (call, jumps, [disp32]).
inline constexpr uint32_t kCode = 0x10000000, kWindow = 0x20000000, kWindowBytes = 0x10000;
inline constexpr uint32_t kFs = kWindow + 0x1000;                       // where fs begins
// Values for programs of several instructions stand here, in every run other ones (Pool of input.hpp). Behind them is room for what is stored.
inline constexpr uint32_t kDoubles = kWindow + 0x9000, kFloats = kWindow + 0x9200, kInts = kWindow + 0x9300, kShorts = kWindow + 0x9400, kLongs = kWindow + 0x9500, kControls = kWindow + 0x9600,
                          kRoom = kWindow + 0x9800;

inline constexpr uint32_t kNoFault = 0xFFFFFFFF;                        // State::vector: the instruction ended as others do
inline constexpr uint32_t kNotRun = 0xFFFFFFFE;                         // this oracle cannot run the case (fs on Windows belongs to the system)
inline constexpr uint32_t kMemoryUnknown = 0xFFFF;                      // changes of memory: not recorded, because the system wrote there while it handled a fault

// The registers before and after. `fx` is an fxsave image: it moves x87, MMX and SSE in one instruction, and the helpers behind fxrstor and fxsave are used by every case.
struct alignas(16) State {
    uint32_t r[8];                                                      // eax ecx edx ebx esp ebp esi edi
    uint32_t eflags;
    uint32_t vector;                                                    // 0 #DE, 3 int3, 4 into, 5 bound, 6 #UD, 13 #GP, 14 #PF, 16 #MF
    uint32_t zero[2];
    uint8_t fx[512];
};
static_assert(sizeof(State) == 0x230);
enum : uint32_t { kFxControl = 0, kFxStatus = 2, kFxTags = 4, kFxMxcsr = 0x18, kFxRegisters = 0x20, kFxXmm = 0xA0, kFxEnd = 0x120 };

// What a register holds when the instruction begins.
enum class Hold : uint8_t {
    Any,                // any number; one time in three one where something goes over
    Stack,              // esp: an address near the end of the window
    Pointer,            // an address in its middle, of any alignment
    Index,              // -64 to 63
    Offset,             // 0 to 127
    Aligned,            // the same, a multiple of 16
    Count,              // cl, a count of a shift: mostly 0 to 33
    Count16,            // the same up to 16: beyond, the double shifts of 16 bits are open
    Repeat,             // ecx of rep: 0 to 8
    Turns,              // ecx of loop and jecxz: small, or any number
    Bit,                // the index of bt in memory: -4096 to 4095
    Accumulator,        // one time in two what eax holds, or ax or al
    High,               // edx before a divide: mostly so small that the quotient fits
    High8,              // eax before a divide of bytes: mostly so small that the quotient fits
    Loops,              // ecx of a loop written out: 1 to 6
};
// What stands in memory where the instruction reads.
enum class Plant : uint8_t {
    None,               // whatever the window holds
    Int8, Int16, Int32, Int64, Float, Double, Ten, Digits, Floats,
    Accumulator, Pair,  // of cmpxchg and cmpxchg8b: one time in two what makes them store
    Bounds,             // of bound
    Flags,              // of popf
    Control, Mxcsr,     // of fldcw and ldmxcsr
    Strings,            // at esi and edi: alike over some elements, near each other one time in two
    Environment, Save, Image,       // of fldenv, frstor, fxrstor: what fnstenv, fnsave, fxsave would have written
    Pool,               // kDoubles and its neighbours
};
// What the floating point unit holds.
enum class Unit : uint8_t {
    Plain,              // as a thread starts: an empty stack, 53 bits, everything masked
    X87,                // some registers in use, 24 or 53 bits, any direction
    Angle, Fraction,    // the same with st0 between 2^-20 and 2^10, or below 1, for the functions that are defined there
    Pending,            // an exception that is not masked and was not delivered
    Mmx,                // mm values; one time in four the tags say that emms ran
    Sse,                // floats in the xmm registers, any direction, sometimes flush-to-zero
    SseInteger,         // xmm registers with any bits
    Numbers,            // Sse without NaNs, for programs: which of two NaNs comes out is not promised, and a program would work on with it
    Mixed,              // Mmx and Sse
};
// How the count of a shift decides which flags the manual leaves open.
enum class Shift : uint8_t { None, Out, Arithmetic, Around, Double };   // shl shr; sar; rol ror rcl rcr; shld shrd
// What is allowed to differ, and in which way.
enum class Rule : uint8_t {
    Exact,
    Near,               // x87 results: one unit in the last place of a double
    Estimate,           // xmm lanes: within the error the manual gives for rcpps and rsqrtps
    Sums,               // xmm lanes: of two NaNs the other one
};

struct Case {
    uint32_t address = 0, exit = 0;         // its first byte, and the two bytes behind it (nop, ret), where the oracle leaves
    uint32_t seed = 0;
    uint32_t runs = 32;
    Hold hold[8] = {};
    // The memory operand: base + index * scale + displacement, behind kFs when fs is 1. 0xFF: no such register.
    uint8_t base = 0xFF, index = 0xFF, scale = 1, fs = 0;
    uint32_t displacement = 0;
    uint8_t operand = 0;                    // 1: there is one
    uint8_t align = 1;                      // what its address must be a multiple of
    uint16_t bytes = 0;
    Plant plant = Plant::None;
    Unit unit = Unit::Plain;
    uint8_t element = 4;                    // of a string instruction, in bytes; of cmpxchg
    uint8_t backwards = 0;                  // 1: DF is set one time in four
    // The comparison
    uint32_t flags = 0;                     // that are defined afterwards
    Shift shift = Shift::None;
    uint8_t count = 0;                      // of the shift, 0 to 31; kInCl: in cl
    uint8_t bits = 32;                      // of its operand
    Rule rule = Rule::Exact;
    uint8_t c1 = 0;                         // C1 of the status word: 0 counts after a fault of the stack, 1 always, 2 never. Elsewhere it is the direction of rounding
    uint8_t status = 0;                     // 1: a status word goes to ax or to memory, 2: an image of the unit goes to memory, with bits that the model does not have
    uint8_t d = 0xFF, s = 0xFF;             // the xmm registers of an SSE instruction; s 0xFF: memory; d kAnyLane: a program, whose NaNs may come from anywhere
    char text[60] = {};
};
inline constexpr uint8_t kInCl = 0xFF, kAnyLane = 0xFE;
static_assert(sizeof(Case) == 112);

struct Header { uint32_t magic, version, cases, code_bytes; };
struct Answers { uint32_t magic, version, cases, zero; uint64_t vectors; };          // `vectors`: hash() of the .vec file they answer
inline constexpr uint32_t kVectorsMagic = 0x43455658, kAnswersMagic = 0x50584558, kVersion = 1;

inline uint64_t hash(const uint8_t* p, uint32_t n) {                    // FNV-1a
    uint64_t h = 0xCBF29CE484222325ull;
    for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

}  // namespace insn
