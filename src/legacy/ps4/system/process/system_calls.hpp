// The `syscall` instruction. libkernel is the only part of the console that has it, and here libkernel is ours; what is left are programs with a kernel library of their own inside.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

namespace nue::legacy::ps4::system::process {

enum class SystemCallWay : uint8_t {
    None,                                                                   // the layer does not have it; `function` is its name
    Posix,                                                                  // -1 in 32 bits and errno
    PosixLong,                                                              // -1 in 64 bits and errno
    Kernel,                                                                 // 0x80020000 + errno
    Plain                                                                   // cannot fail
};
struct SystemCall {
    uint16_t number;
    const char* function;                                                   // what libkernel or libScePosix calls the function that does it
    SystemCallWay way;
    int64_t (*own)(X64Context& c, const uint64_t* arguments) = nullptr;     // or done here: a result, or an errno with a minus
};
const SystemCall* system_call_of(uint64_t number);                         // null: no kernel of this console has it

struct SystemCallResult { uint64_t value = 0; int32_t error = 0; };
SystemCallResult run_system_call(X64Context& c, uint64_t number, const uint64_t (&arguments)[6]);       // stops the title when the layer does not have it

void system_call(X64Context& c);                                            // Services::system_call: the registers before and after the instruction

}  // namespace nue::legacy::ps4::system::process
