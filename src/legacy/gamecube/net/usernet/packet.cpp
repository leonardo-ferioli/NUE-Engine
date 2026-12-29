#include "usernet/packet.hpp"

namespace nue::legacy::gamecube::usernet {

Look look_at(View bytes, Packet& out) {
    if (bytes.size() < 20) return Look::Cut;
    if (bytes[0] >> 4 != 4) return Look::NotIp;
    const size_t header = size_t(bytes[0] & 0x0F) * 4, length = get16(&bytes[2]);
    if (header < 20 || length < header || length > bytes.size()) return Look::Cut;
    out.header = bytes.first(header);
    if (checksum(sum(out.header))) return Look::Checksum;
    out.data = bytes.subspan(header, length - header);
    out.id = get16(&bytes[4]);
    const uint32_t flags = get16(&bytes[6]);
    out.more = flags & 0x2000;
    out.offset = (flags & 0x1FFF) * 8;
    out.protocol = bytes[9];
    out.from = get32(&bytes[12]);
    out.to = get32(&bytes[16]);
    return Look::Good;
}

}  // namespace nue::legacy::gamecube::usernet
