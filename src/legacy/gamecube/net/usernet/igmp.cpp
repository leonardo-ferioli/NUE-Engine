#include "usernet/igmp.hpp"

namespace nue::legacy::gamecube::usernet {
namespace {
enum : uint8_t { kReport1 = 0x12, kReport2 = 0x16, kLeave = 0x17, kReport3 = 0x22 };
}  // namespace

bool igmp(View message, const std::function<void(uint32_t, bool)>& group) {
    if (message.size() < 8 || checksum(sum(message))) return false;
    switch (message[0]) {
    case kReport1: case kReport2: group(get32(&message[4]), true); return true;
    case kLeave: group(get32(&message[4]), false); return true;
    case kReport3: {
        // Records of a kind and a list of senders. Odd kinds hear only those in the list, so an empty one hears nobody; senders are not told apart here.
        size_t at = 8;
        for (uint32_t n = get16(&message[6]); n && at + 8 <= message.size(); --n) {
            const uint32_t kind = message[at], extra = message[at + 1], senders = get16(&message[at + 2]);
            if (kind != 6) group(get32(&message[at + 4]), senders || !(kind & 1));                   // 6: fewer senders than before
            at += 8 + size_t(senders) * 4 + size_t(extra) * 4;
        }
        return true;
    }
    default: return false;
    }
}

}  // namespace nue::legacy::gamecube::usernet
