# Sockets, names and HTTP of this machine

What the network modules of PlayStation 3, Wii U, Wii and GameCube stand on. Each of them translates its console's structures, numbers and options; none of them includes a header of
the host, and none has to know which host it is.

| Header (`include/nue_legacy/host_sockets/`) | |
|---|---|
| `address.hpp` | addresses, their text, and `Reach`: how far a guest's packets may go |
| `socket.hpp` | streams, datagrams, options, groups, `poll()`, the interfaces and name servers of this machine |
| `wake.hpp` | ends a `poll()` from another thread |
| `resolver.hpp` | names to addresses on a thread of their own, and back |
| `ping.hpp` | an ICMP echo |
| `http.hpp` | URLs, and one HTTP/1.1 exchange driven by whoever calls `pump()` |
| `tls.hpp` | the place where a port plugs in TLS |

| Folder | |
|---|---|
| `address/` | kinds and distances of addresses; their text |
| `system/` | `platform.hpp` has the host's headers and, in few functions, what differs between the systems. Errors, interfaces. `later.hpp`: work in a thread that can be forgotten |
| `socket/` | the class, its options, groups, `poll()`, `Waker` |
| `resolver/`, `ping/` | who is asked at once and who by the system |
| `http/` | URLs; the request (`request`), the answer (`answer`, which knows nothing of sockets), the way to the server (`link`), the exchange |

## How far a guest gets

`Reach::Machine` is the default everywhere: nothing listens outside, so no firewall asks, and nothing leaves.

| | `Machine` | `LocalNetwork` | `Internet` |
|---|---|---|---|
| `connect`, `send` to a farther address | `NetworkUnreachable`, no packet | the same | all allowed |
| `bind` to "any", a group, the broadcast address | becomes 127.0.0.1 or ::1, and `local()` says so | as asked | as asked |
| `bind` to another address of this machine | `AddressNotAvailable` | as asked | as asked |
| a socket that sends or listens without `bind` | is bound to the loopback first | the host's choice | the host's choice |
| a stranger that connects or sends a datagram | is dropped and not mentioned | the same, if farther than the local network | heard |
| `join`, `leave`, `send_multicast_through` | succeed; the host never hears of it, because joining sends a packet | as asked | as asked |
| names but `localhost` | `NameNotFound` | `NameNotFound` | the system's resolver |
| `ping` | answers for this machine, without a packet; else `NetworkUnreachable` | as asked, but for groups and broadcast | the same |

The local network: 10/8, 172.16/12, 192.168/16, 169.254/16, fe80::/10, fc00::/7, groups and 255.255.255.255. An address like ::ffff:1.2.3.4 counts as the one inside.
`accept()` and `receive()` pass over at most 64 strangers in one call, so `poll()` may say `kRead` and the call then `WouldBlock`.

## Where the systems differ

The answers are BSD's, which the libraries of the consoles come from.

- **Connecting.** `InProgress`, then `Already` until it is decided, then `IsConnected`; a failure is told once, by `take_error()` or by the next call (Windows' `SO_ERROR` keeps it). "Any address" means this machine. Port 0 is
  `AddressNotAvailable`. After a failure the socket may try again, but not on Apple's systems, where it is of no more use.
- **A closed port of this machine** refuses at once. Windows asks three times, for two seconds; `SIO_TCP_INITIAL_RTO` turns that off (Windows 10 1709 and later).
- **Too early.** Sending or receiving while the connection is made: `WouldBlock`. Without one: `NotConnected`. After `shut_down(Send)`, or when the other side is gone: `ShutDown`, and never a signal. Receiving
  after `shut_down(Receive)`: 0 bytes. The systems do not agree what becomes of bytes that arrive after that.
- **Datagrams.** One that is cut gives `MessageSize` and what fits. A socket that is connected hears of a closed port (`ConnectionRefused`); one with many partners does not (Windows would tell it, and end its next
  `receive`). `available()` is the size of the first datagram everywhere, not the sum. Apple's systems refuse datagrams of more than 9 KB until told otherwise (`MessageSize`), and one with an address on a
  connected socket (`IsConnected`).
- **`poll()`.** A stream that neither listens nor connects is never ready; Linux calls it hung up. One whose connection failed is ready for both directions once the error was taken. The end of the other side's data is `kRead`. A failed connection is `kWrite | kFailed`: `WSAPoll` kept
  silent about it until Windows 10 2004, so there a connection that is being made is looked at with `select()` every 20 ms as well. A socket that is not open is `kFailed`.
- **`close()`** never waits, and what was sent still goes out. Linux would hold the thread for the seconds of `Linger`, and Windows would refuse to close. Whoever has to wait as the console does it before.
- **IPv6** sockets speak to IPv4 addresses as well. An IPv6 address on an IPv4 socket is `FamilyNotSupported`.

### Options

Every option can be written and read back on every system. What a host does not take is remembered and has no effect:

| Option | Has no effect |
|---|---|
| `ReuseAddress`, `ReusePort` of streams | on Windows. `SO_REUSEADDR` lets a second listener steal a port there; a port whose old connections wait to die is free anyway |
| `ReusePort` of datagrams | on Windows it is `SO_REUSEADDR` |
| `Broadcast` of streams; `KeepAlive`, `InlineUrgent` of datagrams | on Windows. Elsewhere the host takes them, and they do nothing there either |
| `TypeOfService` | on Windows, where the administrator marks packets |
| `Linger` | anywhere, but for 0 on a stream: `close()` then resets the connection |

A server that starts again at its port needs `ReuseAddress`. Linux wants it of the old connections too, which have it from their listener, so it has to be set every time; BSD asks only the new one.

`SendBuffer` and `ReceiveBuffer` give back what was asked for, and not the double of it, as Linux does. `MulticastLoop` belongs to the sender, on Windows to the receiver. `NoDelay` of datagrams and the
multicast options of streams are `OptionNotSupported`.

### Errors by system

`errors.cpp` has the table, `test_system.cpp` goes through it. A number without a name is `Unknown`, and the log says which.

| `Error` | Linux, Android, Apple (`errno`) | Windows (`WSA...`) |
|---|---|---|
| `WouldBlock` | `EAGAIN`, `EWOULDBLOCK` | `EWOULDBLOCK` |
| `InProgress` | `EINPROGRESS` | `EWOULDBLOCK` of `connect`; `EINPROGRESS` |
| `Already` | `EALREADY`; a second `connect` | `EALREADY`; a second `connect` |
| `Interrupted` | `EINTR` (`send`, `receive` and `poll` go on by themselves) | `EINTR` |
| `Invalid` | `EINVAL`, `EFAULT` | `EINVAL`, `EFAULT`, `_INVALID_PARAMETER` |
| `NotSocket` | `ENOTSOCK`, `EBADF`; a socket that is not open | `ENOTSOCK`, `EBADF`; the same |
| `AddressRequired` | `EDESTADDRREQ`; a datagram without an address | `EDESTADDRREQ`; the same |
| `AddressInUse` | `EADDRINUSE` | `EADDRINUSE` |
| `AddressNotAvailable` | `EADDRNOTAVAIL`, `ENODEV`; port 0 as a destination | `EADDRNOTAVAIL`; the same |
| `Access` | `EACCES`, `EPERM` (Android: the application has no `INTERNET` permission) | `EACCES` |
| `MessageSize` | `EMSGSIZE`; `MSG_TRUNC` of `recvmsg` | `EMSGSIZE`, also for a datagram that was cut |
| `Protocol` | `EPROTO`, `EPROTOTYPE`, `EPROTONOSUPPORT` | `EPROTOTYPE`, `EPROTONOSUPPORT` |
| `OptionNotSupported` | `ENOPROTOOPT` | `ENOPROTOOPT` |
| `NotSupported` | `EOPNOTSUPP`, `ENOTSUP`, `ESOCKTNOSUPPORT` | `EOPNOTSUPP`, `ESOCKTNOSUPPORT` |
| `FamilyNotSupported` | `EAFNOSUPPORT`, `EPFNOSUPPORT` | `EAFNOSUPPORT`, `EPFNOSUPPORT` |
| `NetworkDown` | `ENETDOWN` | `ENETDOWN`, `SYSNOTREADY`, `NOTINITIALISED` |
| `NetworkUnreachable` | `ENETUNREACH`; beyond `Reach` | `ENETUNREACH`; beyond `Reach` |
| `HostUnreachable` | `EHOSTUNREACH`, `EHOSTDOWN` | `EHOSTUNREACH`, `EHOSTDOWN` |
| `ConnectionReset` | `ECONNRESET`, `ENETRESET` | `ECONNRESET`, `ENETRESET` |
| `ConnectionAborted` | `ECONNABORTED` | `ECONNABORTED` |
| `ConnectionRefused` | `ECONNREFUSED` | `ECONNREFUSED`; `ECONNRESET` of a datagram |
| `NotConnected` | `ENOTCONN` | `ENOTCONN` |
| `IsConnected` | `EISCONN` | `EISCONN` |
| `ShutDown` | `EPIPE`, `ESHUTDOWN` | `ESHUTDOWN` |
| `TimedOut` | `ETIMEDOUT` | `ETIMEDOUT` |
| `NoBuffers` | `ENOBUFS`, `ENOMEM`; `EAI_MEMORY` | `ENOBUFS`, `_NOT_ENOUGH_MEMORY`; `EAI_MEMORY` |
| `TooManyFiles` | `EMFILE`, `ENFILE` | `EMFILE`, `EPROCLIM` |
| `NameNotFound` | `EAI_NONAME` and what has no line of its own here | the same (`HOST_NOT_FOUND`, `NO_DATA`) |
| `NameTryAgain` | `EAI_AGAIN`; no thread to be had | the same (`TRY_AGAIN`) |
| `TlsFailed` | no provider, or its handshake failed | the same |
| `Unknown` | `EAI_FAIL`, and every other number | the same (`NO_RECOVERY`) |

### What a system does not tell

| | Linux | Windows | macOS | iOS | Android |
|---|---|---|---|---|---|
| hardware address of an interface | yes | yes | yes | no | no |
| gateway | yes | yes | no | no | no |
| name servers | yes, `/etc/resolv.conf`: often a server of the machine's own | yes | yes, the same file | no | no |

Zeros or an empty list then. A console's module that has to show something decides itself what.

## Names

A number and `localhost` (127.0.0.1, then ::1) are answered before `look_up()` returns, and `then` is called before that. Another name goes to `getaddrinfo` on a thread of its own, one for each question,
because no system offers a call that can be given up. A `Lookup` that is destroyed forgets the question: nobody waits for the resolver, and `then` does not run any more. If `then` runs at that moment on its
thread, the destructor waits for its end; `then` itself may destroy the `Lookup`.

## An echo

`ping()` goes through a datagram socket for ICMP on Linux, Android and Apple's systems, and through `IcmpSendEcho` on Windows: neither needs rights. A Linux whose `net.ipv4.ping_group_range` leaves the user
out says `Access`. IPv4 only. A console's module that has raw sockets gets no others from here.

## HTTP

`HttpExchange` sends a request and reads one answer over one connection: `Content-Length`, chunks, a body that ends with the connection, `HEAD`, 204, 304; 1xx answers before the real one are passed over;
headers over several lines are joined. It tries every address of a name, each with its part of the time. A refusal (300 and above) that comes while the body is being sent ends the sending; after another
answer it goes on.

- **Limits**: 64 KiB for everything before the body, for the line of a chunk and for what follows the last one: `Protocol` beyond it. No more than 1 MiB waits for `read()`; the server waits then.
- **Refused** (`Protocol`): two different lengths, a length or a chunk that is no number, a header without a name, 101, HTTP/0.9.
- **Refused** (`Invalid`, before anything is sent): a scheme but `http` and `https`, and any method, URL or header that would write a second line.
- **Left to the caller**: redirections (`resolve()` turns a `Location` into a URL), passwords but the URL's own, cookies, `Content-Encoding`, proxies.
- **Missing**: connections that are used for a second exchange, a body of the request that comes in pieces from the caller, HTTP/2, the headers that may follow the last chunk (they are dropped). `cellHttp` and
  `nlibcurl` can both keep a connection; a game that asks for it gets a new one each time, which it can only notice by the time it takes.

## What the sockets do not have

- **Whether the next byte is the urgent one** (`sockatmark`): Windows answers another question under the same name. `poll()` with `kUrgent` says that there is one.
- **Raw sockets**, and headers written by the guest: every system wants an administrator for them.
- `TCP_MAXSEG`, the low-water marks, and what else a console has and no host takes: the console's module remembers it.
- **Time limits** of `send` and `receive`: the module that lets its guest wait has them, with `poll()`.

## TLS

NUE brings none. `set_tls_provider()` takes one from the port; without it a secure connection fails as after a bad handshake, and the log says why once. A session does not say whether it waits to read or to
write, so the exchange asks it again after 10 ms at the latest.

## What the tests check, and where they ran

`tests/legacy/host_sockets/`: everything over the loopback, with the server in the test. No test sends a packet beyond the machine or asks a name server. Without a loopback they are skipped.

| Test | |
|---|---|
| `test_address`, `test_url` | text both ways, kinds, distances; the examples of RFC 3986 |
| `test_stream` | both directions at once in pieces of many sizes, half close, refusal, reset, a port that is taken, urgent data, calls at the wrong moment |
| `test_datagram` | cut, empty, 60000 bytes, one other side, nobody there, odd addresses |
| `test_options` | each option written and read back on both types and families, inherited by accepted sockets, `close()` with something unsent |
| `test_poll` | every direction, limits of time, 200 sockets, sockets that are not open, `Waker` |
| `test_reach` | nothing leaves, nothing listens outside, a group on the loopback |
| `test_strangers` | whoever comes from this machine's own address in the local network is not heard by a socket with `Machine`. Skipped where there is no such address, or where it cannot reach the loopback |
| `test_v6` | streams and datagrams over ::1, to IPv4 from an IPv6 socket, reach, an HTTP server at the second address of `localhost`. Skipped without IPv6 |
| `test_resolver` | numbers, `localhost`, and with a resolver of the test's own: waiting, forgetting, letting go inside `then` |
| `test_ping` | who may be asked, what is answered without asking, the bytes of the packets |
| `test_ping_system` | the system's echo to 127.0.0.1, eight threads at once. Skipped where the system lets nobody ask. That nobody answers, or a router says no, is not tested |
| `test_system` | the interfaces, `/proc/net/route` and `/etc/resolv.conf` as text, the numbers of the errors |
| `test_http_answer` | each kind of answer cut at every byte, what is not HTTP, heads without an end |
| `test_http` | whole exchanges: each kind of body cut at every byte, servers that close, reset, go silent, answer early or talk too much |
| `test_tls` | the provider's place, with one that turns bits around |

CI (`legacy-ppc`, clang) runs all of them on Linux x64, Linux ARM64 and Windows x64, and they pass; Android ARM64 is compiled, and no test runs there. Two are skipped:

- `test_strangers` on Windows. That a stranger is dropped has been seen on Linux only.
- `test_ping_system` on Linux, whose runners let no program ask. So `echo_posix.cpp` has been compiled and never run; the packets that it sends and reads are tested (`test_ping`).

Written, and tried nowhere: everything for Apple's systems, which has not been compiled either; the behaviour of Android; a question to a name server and `look_up_address()` beyond this machine, as `getaddrinfo` was only
asked for `localhost`; `Reach::Internet`; a real TLS library behind the provider; the way around `WSAPoll` on a Windows that needs it (`select()` itself is tested); `TimedOut` and `HostUnreachable` of an echo.
