// Runs one instruction on this machine's processor, from the registers of an X64Context (general, vector, flags, MXCSR, the x87 unit) and back into it. x86-64 hosts with
// AVX and executable memory.
#pragma once
#include "nue_legacy/x64/x64_context.h"

#include <cstddef>
#include <string>

namespace nue::x64test {

class Native {
public:
    Native();
    ~Native();
    bool available() const { return page_ != nullptr; }
    void load(const uint8_t* code, size_t bytes);      // the instruction that run() executes; not a jump and not rip-relative
    void run(X64Context& c);                           // rsp must point to memory
    static std::string name();                         // the processor's: AMD's and Intel's differ where the manuals leave room
private:
    uint8_t* page_ = nullptr;
    uint32_t region_ = 0;
};

}  // namespace nue::x64test
