#include "address/address.hpp"

#include <cstdio>
#include <cstring>

namespace nue::legacy::ps4::net {
namespace {
void bytes_of(uint32_t address, uint8_t b[4]) { std::memcpy(b, &address, 4); }       // network order: the first number is the first byte in memory
}  // namespace

Reach reach_needed(uint32_t address) {
    uint8_t b[4];
    bytes_of(address, b);
    if (b[0] == 127 || address == 0) return Reach::Machine;
    if (b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] < 32) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254) || b[0] >= 224) return Reach::LocalNetwork;
    return Reach::Internet;
}
std::string text_of(uint32_t address) {
    uint8_t b[4];
    bytes_of(address, b);
    char t[16];
    std::snprintf(t, sizeof t, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return t;
}
bool parse(const char* text, uint32_t& out) {
    uint8_t b[4];
    for (int i = 0; i < 4; ++i) {
        unsigned n = 0, digits = 0;
        while (*text >= '0' && *text <= '9' && digits < 4) { n = n * 10 + unsigned(*text++ - '0'); ++digits; }
        if (!digits || digits > 3 || n > 255 || (i < 3 && *text++ != '.')) return false;
        b[i] = uint8_t(n);
    }
    if (*text) return false;
    std::memcpy(&out, b, 4);
    return true;
}

}  // namespace nue::legacy::ps4::net
