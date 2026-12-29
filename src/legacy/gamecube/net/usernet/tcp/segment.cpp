#include "usernet/tcp/segment.hpp"

namespace nue::legacy::gamecube::usernet {
namespace {
enum : uint8_t { kEnd = 0, kNothing = 1, kLongest = 2 };     // options

uint16_t read_longest(View options) {
    for (size_t i = 0; i < options.size() && options[i] != kEnd;) {
        if (options[i] == kNothing) { ++i; continue; }
        if (i + 1 >= options.size() || options[i + 1] < 2 || options[i + 1] > options.size() - i) return 0;
        if (options[i] == kLongest && options[i + 1] == 4) return get16(&options[i + 2]);
        i += options[i + 1];
    }
    return 0;
}
}  // namespace

Look look_at(const Packet& packet, Segment& out) {
    const View s = packet.data;
    if (s.size() < 20) return Look::Cut;
    const size_t header = size_t(s[12] >> 4) * 4;
    if (header < 20 || header > s.size()) return Look::Cut;
    if (checksum(sum(s, pseudo(packet.from, packet.to, kTcp, s.size())))) return Look::Checksum;
    out.from = get16(&s[0]);
    out.to = get16(&s[2]);
    out.sequence = get32(&s[4]);
    out.acknowledged = get32(&s[8]);
    out.flags = s[13] & 0x3F;
    out.window = get16(&s[14]);
    out.longest = out.flags & kSyn ? read_longest(s.subspan(20, header - 20)) : uint16_t(0);
    out.data = s.subspan(header);
    return Look::Good;
}

Bytes write(const Segment& segment, uint32_t from, uint32_t to) {
    const size_t header = segment.longest ? 24 : 20;
    Bytes s;
    s.reserve(header + segment.data.size());
    put16(s, segment.from);
    put16(s, segment.to);
    put32(s, segment.sequence);
    put32(s, segment.acknowledged);
    put8(s, uint32_t(header / 4 << 4));
    put8(s, segment.flags);
    put16(s, segment.window);
    put32(s, 0);                                             // the checksum; nothing is urgent
    if (segment.longest) {
        put8(s, kLongest);
        put8(s, 4);
        put16(s, segment.longest);
    }
    put(s, segment.data);
    set16(&s[16], checksum(sum(s, pseudo(from, to, kTcp, s.size()))));
    return s;
}

}  // namespace nue::legacy::gamecube::usernet
