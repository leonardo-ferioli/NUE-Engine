// __error, sceKernelError.
#include "process/errno.hpp"
#include "process/functions.hpp"

namespace nue::legacy::ps4::system::process {

// Not inlined: a fiber may call this in one thread of the host and go on in another, and a compiler that sees the variable keeps its address.
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
int32_t* error_address() {
    thread_local int32_t value = 0;
    return &value;
}
int32_t get_errno() { return *error_address(); }
void set_errno(int32_t value) { *error_address() = value; }

int32_t* own_error() { return error_address(); }
int32_t sceKernelError(int32_t error) { return error ? kernel_error(error) : 0; }

}  // namespace nue::legacy::ps4::system::process
