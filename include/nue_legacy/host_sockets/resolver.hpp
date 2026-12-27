// Names to addresses with the system's resolver, on a thread of its own: the console's call waits, or goes on, as it does there.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::host_sockets {

struct Resolved { Error error = Error::None; std::string canonical; std::vector<Address> addresses; };
class Lookup {                                       // one question. Destroying it forgets the answer
public:
    virtual ~Lookup() = default;
    virtual bool done() const = 0;
    virtual const Resolved& result() const = 0;      // once done()
    virtual bool wait(uint32_t milliseconds) = 0;    // true: done
};
// Numbers and "localhost" are answered at once, whatever `reach`; other names only with Reach::Internet (NameNotFound otherwise). `then` is called on the resolver's thread.
std::unique_ptr<Lookup> look_up(std::string_view host, Reach reach, std::function<void(const Resolved&)> then = {});
Resolved look_up_address(const Address& address, Reach reach);      // the name of an address; it may take long

}  // namespace nue::legacy::host_sockets
