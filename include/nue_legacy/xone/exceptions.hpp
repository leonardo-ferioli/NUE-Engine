// C++ exceptions of the recompiled code, seen from the layer. Throwing and catching belong to the host program, which has the recompiled functions and their
// unwind tables; the runtime library also throws, and keeps exceptions for later (std::exception_ptr), so it needs these two.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

namespace nue::legacy::xone {

struct CaughtException { uint32_t code; uint64_t object, throw_info, image; };      // `image`: base that the addresses inside throw_info are relative to
struct ExceptionHooks {
    // _CxxThrowException: looks for the handler and does not return. `c` as a host function received it, with the return address at the top of the stack.
    void (*throw_cxx)(X64Context& c, uint64_t object, uint64_t throw_info) = nullptr;
    // The exception of the innermost catch block that is running; false when there is none.
    bool (*current)(X64Context& c, CaughtException* out) = nullptr;
};
void set_exception_hooks(const ExceptionHooks& hooks);          // before starting the title
const ExceptionHooks& exception_hooks();

}  // namespace nue::legacy::xone
