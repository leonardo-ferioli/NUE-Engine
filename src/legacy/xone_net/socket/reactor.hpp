// The thread that watches every socket somebody waits for. It starts with the first one.
#pragma once
#include "socket/socket.hpp"

namespace nue::legacy::xone::net {

void watch(Socket& socket, host::Fd fd, uint32_t wanted);   // 0: stop. With the socket's lock held; Socket::on_ready is called without it

}  // namespace nue::legacy::xone::net
