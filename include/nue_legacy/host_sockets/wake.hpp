// Ends a poll() from another thread: when a socket is closed under a guest that waits for it, when the console's process ends, when there is something new to wait for.
//
//   Poll entries[] = {{&socket, kRead}, {&waker.socket(), kRead}};
//   poll(entries, -1);
//   if (entries[1].ready) waker.clear();            // and then look at what the other thread changed
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

namespace nue::legacy::host_sockets {

class Waker {
public:
    Waker();
    bool is_open() const { return socket_.is_open(); }      // false: this machine has no loopback network
    void wake();                                     // from any thread. The poll() that runs ends, or else the next one, until clear()
    void clear();                                    // by the thread that polls
    const Socket& socket() const { return socket_; }
private:
    Socket socket_;
};

}  // namespace nue::legacy::host_sockets
