#include "winsock/api.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::xone::net {

uint32_t htonl(uint32_t v) { return swap32(v); }
uint16_t htons(uint16_t v) { return swap16(v); }
uint32_t ntohl(uint32_t v) { return swap32(v); }
uint16_t ntohs(uint16_t v) { return swap16(v); }

uint32_t inet_addr(const char* text) {
    uint32_t v = 0;
    if (!text) { kernel::set_last_error(kFault); return 0xFFFFFFFF; }
    if (!*text || (*text == ' ' && !text[1])) return *text ? 0 : 0xFFFFFFFF;
    return parse_v4_loose(text, v) ? v : 0xFFFFFFFF;
}
char* inet_ntoa(uint32_t address) {
    static thread_local char text[16];                      // the thread's, until its next call
    std::snprintf(text, sizeof text, "%s", text_v4(address).c_str());
    return text;
}
int32_t inet_pton(int32_t family, const char* text, void* out) {
    if (!ready()) return -1;
    if (family != kInet && family != kInet6) return result(kNoFamily);
    if (!text || !out) return result(kFault);
    if (family == kInet) { uint32_t v; if (!parse_v4(text, v)) return 0; std::memcpy(out, &v, 4); return 1; }
    uint8_t bytes[16];
    uint32_t scope;
    if (!parse_v6(text, bytes, scope)) return 0;
    std::memcpy(out, bytes, 16);
    return 1;
}
const char* inet_ntop(int32_t family, const void* address, char* out, uint64_t size) {
    if (family != kInet && family != kInet6) { result(kNoFamily); return nullptr; }
    if (!address || !out) { result(kInvalidParameter); return nullptr; }
    std::string t;
    if (family == kInet) { uint32_t v; std::memcpy(&v, address, 4); t = text_v4(v); }
    else { uint8_t b[16]; std::memcpy(b, address, 16); t = text_v6(b); }
    if (size <= t.size()) { result(kInvalid); return nullptr; }
    std::memcpy(out, t.c_str(), t.size() + 1);
    return out;
}

}  // namespace nue::legacy::xone::net
