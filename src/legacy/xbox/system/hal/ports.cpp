// Ports of the processor's other address space, a buffer at a time from one port. None of the console's chips that a title may use is behind one: reads give zeros, but for the
// power management timer, which the bridge has.
#include "hal/hal.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::hal {
namespace {
template <class T> void read(X86Context& ctx, uint32_t port, uint32_t buffer, uint32_t count) {
    Kernel& k = Kernel::of(ctx);
    for (; count; --count, buffer += uint32_t(sizeof(T))) {
        const T value = T(k.bridge.port_in(ctx, port & 0xFFFF, sizeof(T)));
        std::memcpy(k.ptr<uint8_t>(buffer), &value, sizeof(T));
    }
}
void write(X86Context& ctx, uint32_t port, uint32_t width, uint32_t count) {
    Kernel::of(ctx).log_once("xbox: writes " + std::to_string(count) + " times " + std::to_string(width) + " bytes to port " + Kernel::hex(port & 0xFFFF, 4) + ", where nothing is");
}

void READ_PORT_BUFFER_UCHAR(X86Context& ctx, uint32_t port, uint32_t buffer, uint32_t count) { read<uint8_t>(ctx, port, buffer, count); }
void READ_PORT_BUFFER_USHORT(X86Context& ctx, uint32_t port, uint32_t buffer, uint32_t count) { read<uint16_t>(ctx, port, buffer, count); }
void READ_PORT_BUFFER_ULONG(X86Context& ctx, uint32_t port, uint32_t buffer, uint32_t count) { read<uint32_t>(ctx, port, buffer, count); }
void WRITE_PORT_BUFFER_UCHAR(X86Context& ctx, uint32_t port, uint32_t, uint32_t count) { write(ctx, port, 1, count); }
void WRITE_PORT_BUFFER_USHORT(X86Context& ctx, uint32_t port, uint32_t, uint32_t count) { write(ctx, port, 2, count); }
void WRITE_PORT_BUFFER_ULONG(X86Context& ctx, uint32_t port, uint32_t, uint32_t count) { write(ctx, port, 4, count); }
}  // namespace

void add_ports(Exports& e) {
    NUE_XBOX_EXPORT(e, READ_PORT_BUFFER_UCHAR);
    NUE_XBOX_EXPORT(e, READ_PORT_BUFFER_USHORT);
    NUE_XBOX_EXPORT(e, READ_PORT_BUFFER_ULONG);
    NUE_XBOX_EXPORT(e, WRITE_PORT_BUFFER_UCHAR);
    NUE_XBOX_EXPORT(e, WRITE_PORT_BUFFER_USHORT);
    NUE_XBOX_EXPORT(e, WRITE_PORT_BUFFER_ULONG);
}

}  // namespace nue::legacy::xbox::system::hal
