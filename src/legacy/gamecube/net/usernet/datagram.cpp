#include "usernet/datagram.hpp"

namespace nue::legacy::gamecube::usernet {

Look look_at(const Packet& packet, Datagram& out) {
    const View d = packet.data;
    if (d.size() < 8) return Look::Cut;
    const size_t length = get16(&d[4]);
    if (length < 8 || length > d.size()) return Look::Cut;
    if (get16(&d[6]) && checksum(sum(d.first(length), pseudo(packet.from, packet.to, kUdp, length)))) return Look::Checksum;      // 0: the sender did not compute one
    out.from = get16(&d[0]);
    out.to = get16(&d[2]);
    out.data = d.subspan(8, length - 8);
    return Look::Good;
}

void send_datagram(Link& link, uint32_t from, uint16_t from_port, uint32_t to, uint16_t to_port, View data) {
    Bytes d;
    d.reserve(8 + data.size());
    put16(d, from_port);
    put16(d, to_port);
    put16(d, uint32_t(8 + data.size()));
    put16(d, 0);
    put(d, data);
    const uint16_t sum_of_it = checksum(sum(d, pseudo(from, to, kUdp, d.size())));
    set16(&d[6], sum_of_it ? sum_of_it : 0xFFFF);
    link.send(from, to, kUdp, d);
}

}  // namespace nue::legacy::gamecube::usernet
