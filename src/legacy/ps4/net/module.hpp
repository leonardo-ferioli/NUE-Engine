// The parts of the network layer and what they see of each other.
//
//   host/      this machine's sockets, options and resolver; the only folder with system headers   host/host_socket.hpp
//   address/   addresses in the title's layout                                                      address/address.hpp
//   socket/    libSceNet and the POSIX functions: sockets, epoll, resolver
//   control/   libSceNetCtl: is there a connection, and which                                       control, http and online do not open sockets of their own
//   http/      libSceHttp, libSceHttp2, libSceSsl
//   online/    libSceNp*: accounts, trophies, scores... of a console that is offline
#pragma once
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/net/network.hpp"

namespace nue::legacy::ps4::net {

const NetworkConfig& configuration();
constexpr int32_t net_error(int32_t errno_number) { return static_cast<int32_t>(0x80410100u + static_cast<uint32_t>(errno_number)); }        // of libSceNet
void add_socket();                         // socket/exports.cpp
void add_control();                        // control/exports.cpp
void add_http();                           // http/exports.cpp
void add_online();                         // online/exports.cpp

}  // namespace nue::legacy::ps4::net
