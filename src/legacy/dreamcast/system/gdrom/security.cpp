#include "security.hpp"

#include "sector.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::gdrom {

namespace {

// Each value ends a group: a byte without meaning, the length of the group, and the value as its last byte.
std::vector<uint8_t> spread(const std::vector<uint8_t>& values) {
    std::vector<uint8_t> reply(kSecurityBytes, 0);
    size_t at = 0;
    for (const uint8_t v : values) {
        reply[at + 1] = 3;
        reply[at + 2] = v;
        at += 3;
    }
    return reply;
}

}  // namespace

std::vector<uint8_t> security_reply(GdDisc& disc) {
    std::vector<uint8_t> values(kSecurityValues, 0);
    values[0] = 0x10;
    if (disc.kind() == GdDisc::Kind::gd_rom) {
        values[0] = 0x1F;
        uint8_t sector[kUser];
        if (disc.read_data(disc.boot_area(), sector)) {
            std::copy_n(sector + 0x40, 10, values.begin() + 1);
            std::copy_n(sector + 0x10, 16, values.begin() + 11);
            std::copy_n(sector, 16, values.begin() + 27);
        }
    }
    return spread(values);
}

std::vector<uint8_t> command_list() { return spread({0x00, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x20, 0x21, 0x22, 0x30, 0x31, 0x40}); }

std::vector<uint8_t> spread_values(const std::vector<uint8_t>& reply, uint32_t count) {
    std::vector<uint8_t> values;
    for (size_t at = 0; values.size() < count && at + 1 < reply.size();) {
        const size_t group = reply[at + 1];
        if (group < 3 || at + group > reply.size()) break;
        values.push_back(reply[at + group - 1]);
        at += group;
    }
    return values;
}

}  // namespace nue::legacy::dreamcast::system::gdrom
