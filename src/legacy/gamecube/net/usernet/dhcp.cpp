#include "usernet/dhcp.hpp"

namespace nue::legacy::gamecube::usernet {
namespace {
constexpr size_t kFixed = 236, kShortest = 300;              // before the options; clients of BOOTP's time want so many
constexpr uint32_t kCookie = 0x63825363, kLease = 86400;
enum Option : uint8_t {
    kPad = 0, kMask = 1, kRouter = 3, kNames = 6, kBroadcast = 28, kWanted = 50, kTime = 51, kType = 53, kServer = 54, kRenew = 58, kRebind = 59, kEnd = 255,
};
enum Type : uint32_t { kPlain = 0 /* BOOTP */, kDiscover = 1, kOffer = 2, kRequest = 3, kDecline = 4, kAck = 5, kNak = 6, kRelease = 7, kInform = 8 };

struct Asked { uint32_t type = kPlain, wanted = 0, server = 0; };
bool read_options(View options, Asked& out) {
    for (size_t i = 0; i < options.size();) {
        const uint8_t option = options[i++];
        if (option == kPad) continue;
        if (option == kEnd) return true;
        if (i >= options.size() || options[i] > options.size() - i - 1) return false;
        const size_t length = options[i++];
        if (option == kType && length == 1) out.type = options[i];
        if (option == kWanted && length == 4) out.wanted = get32(&options[i]);
        if (option == kServer && length == 4) out.server = get32(&options[i]);
        i += length;
    }
    return true;
}
void add(Bytes& to, uint8_t option, uint32_t value) {
    put8(to, option);
    put8(to, 4);
    put32(to, value);
}
}  // namespace

Dhcp dhcp(View request, const Place& place, DhcpAnswer& out) {
    // A question (1) on Ethernet (1) with addresses of 6 bytes.
    if (request.size() < kFixed || request[0] != 1 || request[1] != 1 || request[2] != 6) return Dhcp::Strange;
    Asked asked;
    if (request.size() >= kFixed + 4 && get32(&request[kFixed]) == kCookie && !read_options(request.subspan(kFixed + 4), asked)) return Dhcp::Strange;
    const uint32_t has = get32(&request[12]);                // the address it already uses
    uint32_t type = kPlain;
    switch (asked.type) {
    case kPlain: break;
    case kDiscover: type = kOffer; break;
    case kRequest: {
        if (asked.server && asked.server != place.gateway) return Dhcp::Nothing;       // it took somebody else's offer
        const uint32_t wanted = asked.wanted ? asked.wanted : has;
        type = wanted == place.guest ? kAck : kNak;          // no: an address of another network that the console remembers. It asks anew
        break;
    }
    case kInform: type = kAck; break;
    case kDecline: case kRelease: return Dhcp::Nothing;
    default: return Dhcp::Strange;
    }

    Bytes& m = out.message;
    m.assign(request.begin(), request.begin() + std::ptrdiff_t(kFixed));      // its number, its flags and its hardware address go back
    m[0] = 2;
    m[3] = 0;
    set16(&m[8], 0);
    if (type == kNak) set32(&m[12], 0);
    set32(&m[16], type == kNak || asked.type == kInform ? 0 : place.guest);
    set32(&m[20], 0);
    for (size_t i = 44; i < kFixed; ++i) m[i] = 0;           // the server's name and the file to start from
    put32(m, kCookie);
    if (type != kPlain) {
        put8(m, kType);
        put8(m, 1);
        put8(m, type);
        add(m, kServer, place.gateway);
    }
    if (type == kOffer || (type == kAck && asked.type != kInform)) {
        add(m, kTime, kLease);
        add(m, kRenew, kLease / 2);
        add(m, kRebind, kLease / 8 * 7);
    }
    if (type != kNak) {
        add(m, kMask, place.mask);
        add(m, kRouter, place.gateway);
        add(m, kNames, place.gateway);
        add(m, kBroadcast, place.guest | ~place.mask);
    }
    put8(m, kEnd);
    if (m.size() < kShortest) m.resize(kShortest);

    // Who has no address yet may not be able to hear its own, and says so with a flag.
    const bool to_all = type == kNak || get16(&request[10]) & 0x8000;
    out.to = has && type != kNak ? has : to_all ? 0xFFFFFFFF : place.guest;
    return Dhcp::Answered;
}

}  // namespace nue::legacy::gamecube::usernet
