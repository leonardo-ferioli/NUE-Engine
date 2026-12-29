// The write-gather pipe: stores of any width become one stream, which leaves in blocks of 32 bytes. What fills no block waits for more, as on the console, where a
// program ends a list of commands with 32 bytes of zeros.
#include "guest_impl.hpp"

#include <cstring>

namespace nue::legacy::dol::bridge {

void GuestImpl::pipe_bytes(uint64_t value, uint32_t bytes) {
    for (uint32_t shift = 8 * bytes; shift > 0;) pipe_.bytes[pipe_.count++] = uint8_t(value >> (shift -= 8));
    if (pipe_.count >= 32) pipe_full();
}

void GuestImpl::pipe_full() {
    uint8_t out[sizeof pipe_.bytes];
    const uint32_t whole = pipe_.count & ~31u;
    std::memcpy(out, pipe_.bytes, whole);
    pipe_.count -= whole;
    std::memmove(pipe_.bytes, pipe_.bytes + whole, pipe_.count);
    if (target_) return target_->pipe({out, whole});
    if (!told_pipe_) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the program writes to the graphics pipe and nobody takes it (set_pipe)");
    told_pipe_ = true;
}

}  // namespace nue::legacy::dol::bridge
