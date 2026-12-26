// The functions of ws2_32.dll, as the guest calls them (Windows' documentation has each). A function that fails returns -1, or what is said here, and leaves its
// error in the thread's last error, where WSAGetLastError and GetLastError read it.
#pragma once
#include "address/address.hpp"
#include "socket/socket.hpp"

namespace nue::legacy::xone::net {

using Bool = int32_t;
using host::Buffer;

struct WsaData { uint16_t version, high_version, max_sockets, max_datagram; char* vendor; char description[257], status[129]; };
struct FdSet { uint32_t count; uint64_t sockets[64]; };
struct TimeValue { int32_t seconds, microseconds; };
struct PollEntry { uint64_t socket; int16_t events, happened; };
struct HostEntry { char* name; char** aliases; int16_t family, length; char** addresses; };
struct AddressInfo { int32_t flags, family, type, protocol; uint64_t size; char* canonical; void* address; AddressInfo* next; };
struct AddressInfoW { int32_t flags, family, type, protocol; uint64_t size; char16_t* canonical; void* address; AddressInfoW* next; };
static_assert(sizeof(WsaData) == 408 && sizeof(FdSet) == 520 && sizeof(HostEntry) == 32 && sizeof(AddressInfo) == 48);

// startup.cpp
int32_t WSAStartup(uint16_t version, WsaData* data);
int32_t WSACleanup();
int32_t WSAGetLastError();
void WSASetLastError(int32_t error);
bool ready();                                               // for the others: is there a WSAStartup? Sets the error
inline int32_t result(int32_t error) { if (!error) return 0; kernel::set_last_error(uint32_t(error)); return -1; }
Ref<Socket> socket_of(uint64_t handle);                     // null: the error is set
uint64_t open_handle_for(Ref<Socket> s);

// calls.cpp
uint64_t socket(int32_t family, int32_t type, int32_t protocol);
uint64_t WSASocketW(int32_t family, int32_t type, int32_t protocol, void* information, uint32_t group, uint32_t flags);
int32_t closesocket(uint64_t s);
int32_t bind(uint64_t s, const void* address, int32_t size);
int32_t connect(uint64_t s, const void* address, int32_t size);
int32_t listen(uint64_t s, int32_t backlog);
uint64_t accept(uint64_t s, void* address, int32_t* size);
int32_t send(uint64_t s, const char* data, int32_t size, int32_t flags);
int32_t sendto(uint64_t s, const char* data, int32_t size, int32_t flags, const void* to, int32_t to_size);
int32_t recv(uint64_t s, char* data, int32_t size, int32_t flags);
int32_t recvfrom(uint64_t s, char* data, int32_t size, int32_t flags, void* from, int32_t* from_size);
int32_t shutdown(uint64_t s, int32_t how);
int32_t getsockname(uint64_t s, void* address, int32_t* size);
int32_t getpeername(uint64_t s, void* address, int32_t* size);
int32_t setsockopt(uint64_t s, int32_t level, int32_t name, const void* value, int32_t size);
int32_t getsockopt(uint64_t s, int32_t level, int32_t name, void* value, int32_t* size);
int32_t ioctlsocket(uint64_t s, uint32_t command, uint32_t* argument);

// overlapped.cpp
int32_t WSASend(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* sent, uint32_t flags, Overlapped* o, uint64_t routine);
int32_t WSASendTo(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* sent, uint32_t flags, const void* to, int32_t to_size, Overlapped* o, uint64_t routine);
int32_t WSARecv(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* received, uint32_t* flags, Overlapped* o, uint64_t routine);
int32_t WSARecvFrom(uint64_t s, const Buffer* buffers, uint32_t count, uint32_t* received, uint32_t* flags, void* from, int32_t* from_size, Overlapped* o, uint64_t routine);
Bool WSAGetOverlappedResult(uint64_t s, Overlapped* o, uint32_t* bytes, Bool wait, uint32_t* flags);

// waits.cpp
uint64_t WSACreateEvent();
Bool WSACloseEvent(uint64_t event);
Bool WSASetEvent(uint64_t event);
Bool WSAResetEvent(uint64_t event);
uint32_t WSAWaitForMultipleEvents(uint32_t count, const uint64_t* events, Bool all, uint32_t milliseconds, Bool alertable);
int32_t WSAEventSelect(uint64_t s, uint64_t event, int32_t which);
int32_t WSAEnumNetworkEvents(uint64_t s, uint64_t event, NetworkEvents* out);
int32_t select(int32_t, FdSet* read, FdSet* write, FdSet* except, const TimeValue* timeout);
int32_t WSAFDIsSet(uint64_t s, const FdSet* set);           // exported as __WSAFDIsSet
int32_t WSAPoll(PollEntry* entries, uint32_t count, int32_t milliseconds);

// names.cpp
int32_t gethostname(char* name, int32_t size);
HostEntry* gethostbyname(const char* name);
HostEntry* gethostbyaddr(const void* address, int32_t size, int32_t family);
int32_t getaddrinfo(const char* node, const char* service, const AddressInfo* hints, AddressInfo** out);
void freeaddrinfo(AddressInfo* list);
int32_t getnameinfo(const void* address, int32_t size, char* node, uint32_t node_size, char* service, uint32_t service_size, int32_t flags);
int32_t GetAddrInfoW(const char16_t* node, const char16_t* service, const AddressInfoW* hints, AddressInfoW** out);
void FreeAddrInfoW(AddressInfoW* list);

// text.cpp
uint32_t htonl(uint32_t v);
uint16_t htons(uint16_t v);
uint32_t ntohl(uint32_t v);
uint16_t ntohs(uint16_t v);
uint32_t inet_addr(const char* text);
char* inet_ntoa(uint32_t address);
int32_t inet_pton(int32_t family, const char* text, void* out);
const char* inet_ntop(int32_t family, const void* address, char* out, uint64_t size);

}  // namespace nue::legacy::xone::net
