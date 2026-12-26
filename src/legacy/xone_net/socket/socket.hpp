// A guest's socket: one non-blocking socket of the host, and who waits for it. The guest's blocking calls, overlapped operations and network events are all made
// here from the host's "ready" (socket/reactor.hpp), so they are the same on every system.
#pragma once
#include "host/host_socket.hpp"
#include "kernel/completion.hpp"
#include "nue_legacy/xone_net/network.hpp"

#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace nue::legacy::xone::net {

using kernel::Handle;
using kernel::Overlapped;
using kernel::Ref;

// WSASend, WSARecv and the like that will end later.
struct Operation {
    Overlapped* overlapped = nullptr;
    std::vector<host::Buffer> buffers;
    uint32_t flags = 0, done = 0;
    bool addressed = false;                                 // a send: `to` is the destination. A receive: who sent it goes to from, from_size
    Address to;
    void* from = nullptr;
    int32_t* from_size = nullptr;
};

struct Waiter { uint32_t wanted; kernel::Event* event; };   // a thread inside a call; both live on its stack

enum : uint32_t { kEventRead = 1, kEventWrite = 2, kEventUrgent = 4, kEventAccept = 8, kEventConnect = 16, kEventClose = 32 };       // FD_
struct NetworkEvents { int32_t happened; int32_t errors[10]; };
// WSAEventSelect. An event is told once, until the program makes the call that allows it again.
struct Selection {
    Ref<kernel::Event> event;
    uint32_t selected = 0, armed = 0, recorded = 0;
    int32_t errors[10] = {};
};

class Socket final : public kernel::IoObject {
public:
    Socket(int32_t family, int32_t type, int32_t protocol, host::Fd fd) : IoObject(kernel::Kind::Socket), family(family), type(type), protocol(protocol), fd_(fd) {}
    ~Socket() override;
    void closed() override;                                 // closesocket: what was going on is aborted

    const int32_t family, type, protocol;

    int32_t bind(const Address& a);
    int32_t connect(const Address& a);
    int32_t listen(int32_t backlog);
    int32_t accept(Ref<Socket>& out, Address& from);
    int32_t send(const host::Buffer* buffers, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent);
    int32_t receive(const host::Buffer* buffers, uint32_t count, uint32_t& flags, Address* from, uint32_t& received);
    int32_t send_later(std::unique_ptr<Operation> op, uint32_t& sent);          // 0: it ended already; kPending
    int32_t receive_later(std::unique_ptr<Operation> op, uint32_t& received);
    int32_t shut_down(int32_t how);
    int32_t local_name(Address& out);
    int32_t peer_name(Address& out);
    int32_t set_option(int32_t level, int32_t name, const void* value, int32_t size);
    int32_t get_option(int32_t level, int32_t name, void* value, int32_t& size);
    int32_t set_nonblocking(bool on);
    int32_t available(uint32_t& bytes);
    int32_t at_mark(uint32_t& yes);
    bool cancel(const Overlapped* one);                     // all of them when null; true when there was something

    // For select and WSAPoll. `is_ready` asks now; add_waiter sets the event when one of `wanted` may have happened.
    uint32_t is_ready(uint32_t wanted);
    void add_waiter(Waiter& w);
    void remove_waiter(Waiter& w);

    int32_t select_events(Ref<kernel::Event> event, uint32_t which);
    int32_t take_events(kernel::Event* reset, NetworkEvents& out);

    void on_ready(uint32_t what);                           // from the reactor's thread

private:
    using Clock = std::chrono::steady_clock;
    template <class Attempt> int32_t until_done(uint32_t wanted, int32_t timeout, Attempt attempt);
    int32_t send_now(const host::Buffer* buffers, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent);
    int32_t receive_now(const host::Buffer* buffers, uint32_t count, uint32_t& flags, Address* from, uint32_t& received);
    int32_t may_send(const Address* to);
    int32_t may_receive() const;
    int32_t bind_first();
    int32_t route(Address& a) const;
    void settle_connect();
    int32_t attempt_send(Operation& op);
    int32_t attempt_receive(Operation& op);
    void finish(Operation& op, int32_t error);
    void tell(uint32_t event, int32_t error);
    void look_for_events(uint32_t what);
    void allow(uint32_t event);
    uint32_t wanted_events() const;
    uint32_t poll_now(uint32_t wanted);
    void refresh();                                         // tells the reactor what to watch; mutex_ locked

    std::mutex mutex_;                                      // locked before the reactor's and the dispatcher's
    host::Fd fd_;
    bool nonblocking_ = false, bound_ = false, any_ = false, listening_ = false, connecting_ = false, connected_ = false, only_v6_ = true;
    bool send_shut_ = false, receive_shut_ = false, broadcast_ = false;
    int32_t connect_error_ = 0, error_ = 0;                 // error_: what SO_ERROR will say
    int32_t send_timeout_ = 0, receive_timeout_ = 0, send_buffer_ = 65536, receive_buffer_ = 65536;
    std::deque<std::unique_ptr<Operation>> sends_, receives_;
    std::vector<Waiter*> waiters_;
    Selection selection_;
};

int32_t open_socket(int32_t family, int32_t type, int32_t protocol, Ref<Socket>& out);
const NetworkConfig& network();
uint32_t windows_error(const Socket& socket, int32_t error);            // as completion ports tell it, and back
int32_t socket_error(const Socket& socket, uint32_t error);

}  // namespace nue::legacy::xone::net
