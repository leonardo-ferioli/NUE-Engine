// The oracle: a 32-bit program that runs the cases of a .vec file on the processor and writes what became of the registers, the flags, the floating point unit and the
// memory. It has no C library, so it can be made on a host that has none for 32 bits: clang and lld are enough.
//
//   main.cpp      reads the cases, compares and writes                enter.cpp     into the bytes of a case and out of them
//   linux.cpp     system calls, signals                               windows.cpp   kernel32, a vectored exception handler
//
// In 64-bit mode the same bytes mean something else: 40 to 4F are prefixes, [disp32] is relative to rip, push takes 8 bytes, and pushad, daa or bound do not exist.
#pragma once
#include "../input.hpp"

#include <stddef.h>

namespace oracle {
using namespace insn;

// The only memory the bytes under test must not know about: enter.cpp names it by its address, because every register belongs to the case.
struct Board {
    State state;                                                        // 0x000
    uint32_t host_esp;                                                  // 0x230
    uint32_t target;                                                    // 0x234
};
inline constexpr uint32_t kBoard = 0x30000000, kBoardBytes = 0x10000;
inline Board& board() { return *reinterpret_cast<Board*>(kBoard); }

void enter();                                                           // loads board().state, goes to board().target
void leave_case();                                                      // where the case goes when it is over, or when it faulted: stores the state and returns from enter()

// ---- the system
bool map(uint32_t address, uint32_t bytes, bool execute);               // memory at that very address, zero
uint8_t* load(const char* path, uint32_t& bytes);                       // a whole file; null: there is none
bool create(const char* path);                                          // the file that write() goes to
bool write(const void* data, uint32_t bytes);
void print(const char* text);
[[noreturn]] void stop(int code);
void catch_faults();                                                    // a fault puts its vector into the board and goes on at leave_case()
extern const bool kHasFs;                                               // fs can be made to begin at kFs
extern const bool kKeepsStack;                                          // a fault leaves the memory below esp alone

int run(const char* vectors, const char* answers);                      // main.cpp: the exit code
[[noreturn]] void lost(uint32_t eip);                                   // a fault that no case may have: says where, and stops

}  // namespace oracle
