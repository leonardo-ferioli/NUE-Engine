// The sockets of this machine: Berkeley sockets or Windows Sockets, always non-blocking, with the guest's addresses and error numbers. The only folder that knows the host's.
#pragma once
#include "address/address.hpp"
#include "errors.hpp"

#include <vector>

namespace nue::legacy::xone::net::host {

using Fd = intptr_t;
inline constexpr Fd kNone = -1;
struct Buffer { uint32_t size; char* data; };                // WSABUF
static_assert(sizeof(Buffer) == 16);

// Each returns 0 or an Error.
int32_t open(int32_t family, int32_t type, int32_t protocol, Fd& out);
void close(Fd fd);
int32_t bind(Fd fd, const Address& a);
int32_t connect(Fd fd, const Address& a);                   // kWouldBlock: it goes on; poll says kWrite when it ended, take_error how
int32_t listen(Fd fd, int32_t backlog);
int32_t accept(Fd fd, Fd& out, Address& from);
int32_t send(Fd fd, const Buffer* buffers, uint32_t count, uint32_t flags, const Address* to, uint32_t& sent);
int32_t receive(Fd fd, const Buffer* buffers, uint32_t count, uint32_t& flags, Address* from, uint32_t& received);       // kMessageSize: a datagram was cut; `received` has what fits
int32_t shut_down(Fd fd, int32_t how);
int32_t local_name(Fd fd, Address& out);
int32_t peer_name(Fd fd, Address& out);
int32_t available(Fd fd, uint32_t& bytes);
int32_t at_mark(Fd fd, uint32_t& yes);
int32_t take_error(Fd fd);

// `level` and `name` with the numbers of Windows; `value` and `size` with the guest's shape.
int32_t set_option(Fd fd, int32_t level, int32_t name, const void* value, int32_t size);
int32_t get_option(Fd fd, int32_t level, int32_t name, void* value, int32_t& size);

enum : uint32_t { kRead = 1, kWrite = 2, kUrgent = 4, kFailed = 8 };
struct Poll { Fd fd; uint32_t wanted, ready; };
void poll(Poll* entries, size_t count, int64_t milliseconds);      // -1: until something happens

int32_t resolve(const char* name, int32_t family, std::vector<Address>& out, std::string& canonical);     // the system's resolver
int32_t reverse(const Address& a, std::string& out);
int32_t service_port(const char* name, const char* protocol, uint16_t& network_order);
bool service_name(uint16_t network_order, const char* protocol, std::string& out);

int32_t start();                                            // once, before the rest

}  // namespace nue::legacy::xone::net::host
