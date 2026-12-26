// C++ exceptions of the recompiled code, seen from the layer. Throwing and catching belong to the host program, which has the recompiled functions and their
// unwind tables; the runtime library also throws, and keeps exceptions for later (std::exception_ptr), so it needs these.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

namespace nue::legacy::xone {

struct CaughtException { uint32_t code; uint64_t object, throw_info, image; };      // `image`: base that the addresses inside throw_info are relative to
struct ExceptionHooks {
    // _CxxThrowException: looks for the handler and does not return. `c` as a host function received it, with the return address at the top of the stack.
    void (*throw_cxx)(X64Context& c, uint64_t object, uint64_t throw_info) = nullptr;
    // The exception of the innermost catch block that is running; false when there is none.
    bool (*current)(X64Context& c, CaughtException* out) = nullptr;
    // The layer throws types of its own (std::length_error, Platform::Exception). Their ThrowInfo and what it leads to are laid out as the compiler does, with
    // addresses relative to `image`, inside [image, image + size); destructors and copy constructors are host functions in there. Called by set_exception_hooks.
    void (*own_types)(uint64_t image, uint32_t size) = nullptr;
};
void set_exception_hooks(const ExceptionHooks& hooks);          // before starting the title
const ExceptionHooks& exception_hooks();

}  // namespace nue::legacy::xone
