#include "address/address.hpp"
#include "errors.hpp"

#include <algorithm>

namespace nue::legacy::xone::net {

static constexpr uint8_t kMappedPrefix[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};

Address Address::loopback(int32_t family) {
    Address a = any(family);
    if (family == kInet6) a.v6[15] = 1; else a.v4 = swap32(0x7F000001);
    return a;
}
bool Address::is_any() const {
    if (family != kInet6) return v4 == 0;
    return std::all_of(v6, v6 + 16, [](uint8_t b) { return b == 0; });
}
bool Address::is_mapped() const { return family == kInet6 && std::memcmp(v6, kMappedPrefix, 12) == 0; }
uint32_t Address::ipv4_part() const {
    uint32_t v = v4;
    if (family == kInet6) std::memcpy(&v, v6 + 12, 4);
    return swap32(v);
}

int32_t read_address(const void* from, int32_t size, int32_t family, Address& out) {
    if (!from || size < 16) return kFault;
    std::memcpy(&out, from, 2);
    if (out.family != family) return kNoFamily;
    if (size < out.size()) return kFault;
    std::memcpy(static_cast<void*>(&out), from, size_t(out.size()));
    return kOk;
}
void write_address(const Address& a, void* to, int32_t* size) {
    if (!size) return;
    if (to) std::memcpy(to, &a, size_t(std::clamp(*size, 0, a.size())));
    *size = a.size();
}

bool reachable(const Address& a, Reach reach) {
    if (reach == Reach::Internet) return true;
    if (a.family == kInet6 && !a.is_mapped()) {
        uint8_t loopback[16] = {};
        loopback[15] = 1;
        if (a.is_any() || std::memcmp(a.v6, loopback, 16) == 0) return true;
        return reach == Reach::LocalNetwork && ((a.v6[0] == 0xFE && (a.v6[1] & 0xC0) == 0x80) || (a.v6[0] & 0xFE) == 0xFC || a.v6[0] == 0xFF);
    }
    const uint32_t v = a.ipv4_part();
    if (v == 0 || v >> 24 == 127) return true;
    return reach == Reach::LocalNetwork && (v >> 24 == 10 || v >> 20 == 0xAC1 || v >> 16 == 0xC0A8 || v >> 16 == 0xA9FE || v >> 28 == 0xE || v == 0xFFFFFFFF);
}

}  // namespace nue::legacy::xone::net
