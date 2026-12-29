#include "usernet/arp.hpp"

namespace nue::legacy::gamecube::usernet {
namespace {
enum : uint32_t { kEthernet = 1, kIpv4 = 0x0800, kRequest = 1, kReply = 2 };
}  // namespace

bool arp(View request, Arp& out) {
    if (request.size() < 28 || get16(&request[0]) != kEthernet || get16(&request[2]) != kIpv4 || request[4] != 6 || request[5] != 4) return false;
    out.sender = get32(&request[14]);
    const uint32_t wanted = get32(&request[24]);
    if (get16(&request[6]) == kReply) return true;           // of a guest that answers everybody: nobody asked, and its address is worth knowing
    if (get16(&request[6]) != kRequest) return false;
    // A console that has just been given an address asks whether somebody else has it, in one of two ways. Nobody has.
    if (!out.sender || out.sender == wanted) return true;
    out.answered = true;
    put16(out.answer, kEthernet);
    put16(out.answer, kIpv4);
    put8(out.answer, 6);
    put8(out.answer, 4);
    put16(out.answer, kReply);
    put(out.answer, kMac);
    put32(out.answer, wanted);
    put(out.answer, request.subspan(8, 10));                 // the one who asked, both its addresses
    return true;
}

}  // namespace nue::legacy::gamecube::usernet
