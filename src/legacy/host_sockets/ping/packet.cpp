// Type, code, checksum, identifier, number, and the data that comes back.
#include "ping/packet.hpp"

#include <algorithm>
#include <cstddef>

namespace nue::legacy::host_sockets::host {
namespace {
constexpr uint8_t kRequest = 8, kAnswer = 0;
constexpr size_t kHead = 8;

void put(std::vector<uint8_t>& p, size_t at, uint16_t v) { p[at] = uint8_t(v >> 8); p[at + 1] = uint8_t(v); }
uint16_t checksum(std::span<const uint8_t> p) {             // RFC 1071: words of the network's order, carries added again
    uint32_t sum = 0;
    for (size_t i = 0; i < p.size(); ++i) sum += i & 1 ? uint32_t(p[i]) : uint32_t(p[i]) << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return uint16_t(~sum);
}
}  // namespace

std::vector<uint8_t> echo_request(uint16_t identifier, uint16_t number, std::span<const uint8_t> data) {
    std::vector<uint8_t> p(kHead + data.size());
    p[0] = kRequest;
    put(p, 4, identifier);
    put(p, 6, number);
    std::copy(data.begin(), data.end(), p.begin() + kHead);
    put(p, 2, checksum(p));
    return p;
}

bool echo_answer(std::span<const uint8_t> p, uint16_t number, std::vector<uint8_t>& data) {
    if (!p.empty() && p[0] >> 4 == 4) p = p.subspan(std::min(size_t(p[0] & 15) * 4, p.size()));       // Apple's systems leave the header of the IP packet before it
    if (p.size() < kHead || p[0] != kAnswer || p[1] != 0 || (p[6] << 8 | p[7]) != number) return false;
    data.assign(p.begin() + kHead, p.end());
    return true;
}

}  // namespace nue::legacy::host_sockets::host
