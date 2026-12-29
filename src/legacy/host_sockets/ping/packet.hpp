// The packets of an ICMP echo (RFC 792).
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::host_sockets::host {

std::vector<uint8_t> echo_request(uint16_t identifier, uint16_t number, std::span<const uint8_t> data);
// Whether this answers the request of that number, and with what. The identifier is not looked at: Linux puts its own in, and gives a socket only its own answers.
bool echo_answer(std::span<const uint8_t> packet, uint16_t number, std::vector<uint8_t>& data);

}  // namespace nue::legacy::host_sockets::host
