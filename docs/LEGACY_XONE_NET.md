# legacy_xone_net: the network of an Xbox One title

`ws2_32.dll` for a recompiled title, over the sockets of the machine it runs on: Windows, Linux and Android. A module of its own next to `legacy_xone`
(`docs/LEGACY_XONE.md`): a title that never opens a socket does not link it. Option `NUE_WITH_LEGACY_XONE_NET` (needs `NUE_WITH_LEGACY_XONE`), target
`nue::legacy_xone_net`.

```cpp
#include "nue_legacy/xone_net/network.hpp"

xone::net::add_network();                                           // before load_image
xone::net::add_network({.reach = xone::net::Reach::LocalNetwork});  // or this one
```

## How far a title reaches

`NetworkConfig::reach` says it, and by default it is only this machine:

| Reach | The title's sockets |
|---|---|
| `Machine` | A network where nobody else is. Binding to "any address" takes the loopback one, so nothing listens outside this machine and no firewall asks. `getsockname` still says "any", and joining a multicast group is accepted without effect. Another address answers `WSAENETUNREACH`; names other than the machine's own are not found |
| `LocalNetwork` | Private, link-local, multicast and broadcast addresses too: play with others in the house |
| `Internet` | Everything, with the system's resolver for names |

This is about sockets only. Xbox Live is a matter of the Windows Runtime classes, which answer offline; nothing here talks to a service of Microsoft.

## Inside

| Folder | What it does |
|---|---|
| `host/` | This machine's sockets, options and resolver. The only folder with system headers |
| `address/` | Addresses as the guest lays them out, their text, how far each one is |
| `socket/` | A guest's socket: calls that wait, overlapped operations, network events, and the thread that watches sockets |
| `winsock/` | The functions of the library, with its errors |

The host's sockets never block. What cannot be done at once is left to one thread, `guest network`, which waits for all of them (`poll`) and starts with the
first socket that needs it. A blocking call sleeps on an event of the layer's kernel; an overlapped operation ends in the event or completion port it was given.
All of it behaves the same on each system, and closing a socket always wakes up whoever waits on it.

A socket is an object of the layer's kernel: `CreateIoCompletionPort`, `GetQueuedCompletionStatus` and `CloseHandle` take it.

## What is not there

- Completion routines (the last parameter of `WSARecv` and the like): `WSAEOPNOTSUPP` and a line in the log. The layer's kernel has no alertable waits.
- Raw sockets, `WSAIoctl`, `AcceptEx`, `ConnectEx`, `TransmitFile`, and the console's secure device associations.

## Tests

`ctest -R legacy_xone_net`. `winsock_windows` runs each script on the module and on the `ws2_32.dll` of this Windows, all on loopback, and compares every line;
`winsock_windows <script>` runs one of them. `network` has what is the module's own: how far a title reaches, and many operations at once in a completion port.
On ARM64: `python tests/legacy/xone/run_arm64.py --module xone_net <Windows build> <Android arm64 build>`.
