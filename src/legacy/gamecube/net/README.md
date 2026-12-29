# The GameCube's links: Broadband Adapter and Game Boy Advance cable

`include/nue_legacy/gamecube/net/net.hpp` has both. `Broadband` is a device of the expansion interface (channel 0, slot 2) with a small network behind it; `make_gba_cable` is a device of the
serial interface that speaks with whatever is at its other end.

| Folder | |
|---|---|
| `broadband/` | `adapter`: the bytes of the expansion interface. `shim`: the adapter's own registers and the question it asks its driver. `chip`, `ports`, `transmit`, `receive`, `filter`: the Ethernet chip. `wire.hpp`: what is at the other end of its cable |
| `usernet/` | the network: `network` takes the guest's frames and has those for it; `place` knows the addresses; `arp`, `dhcp`, `icmp`, `igmp`, `udp`, `dns`, `fragments`, `tcp/` |
| `broadband.cpp` | the two together |
| `cable/` | the Game Boy Advance cable |
| `third_party/libogc/` | the answer to the adapter's question (zlib licence) |

## What a port does with it

- `pump()` once a field, or more often: the host's sockets are looked at then and when the guest sends something, so an answer waits for the next one. There is no thread here; a name or an echo that has to leave the machine waits on one of `host_sockets`.
- **The interrupt.** The device sits on channel 0, but its interrupt line leads to channel 2: `interrupt_changed` has to set the external interrupt of channel 2 from `interrupt()`. Drivers acknowledge it there.
- `NetDesc::reach` is `Machine` unless somebody asks for more. `mac` should differ between consoles in one network.
- `NetDesc::udp_ports`, `tcp_ports`: a game that waits to be called (the host of a game in the local network) names its port to nobody, so the port of NUE names it here. The host's port of that number is then the
  game's. Ports from which the game sends need no mention. The layer knows no game and has no list.

## The network

| | `Machine` | `LocalNetwork`, `Internet` |
|---|---|---|
| The guest's address (DHCP gives it; one set by hand in the console works too) | 10.0.0.2 / 24 | the host's own, with its mask |
| Gateway and name server | 10.0.0.1, which is this machine: its services are there, and who connects from it comes from there | the host's gateway; if the system does not tell, the first address of the network |
| Farther addresses | UDP and echoes: ICMP "network unreachable". TCP: a reset | as far as `host_sockets` lets them (see its README) |
| Broadcast, groups | nobody hears them | go out through the host's interface; what comes back from the guest itself is left out |

The guest has the host's address on purpose: games in a local network tell each other their addresses inside their packets, and those have to be true. The price: guest and host cannot speak to each other then, and
two consoles on one machine do not find each other over it.

- **ARP** says for every address that it is here. Two questions stay without an answer: "is this address free?" and "I have this address".
- **DHCP** gives always the same address, for a day; a request for another one is refused. It answers BOOTP and `INFORM` too.
- **DNS** only at the gateway's port 53, over UDP: addresses of IPv4 through `host_sockets::look_up`; an empty answer for IPv6; "not implemented" for the rest, with a line in the log. Without `Internet` only numbers
  and `localhost` have an address. A guest that names another server speaks with that one by itself.
- **UDP**: a socket for each port of the guest, with the same number if it is free, 64 at most (the longest silent goes). Who writes to the socket reaches the guest, also if it was not asked.
- **TCP** ends here and begins again as a connection of the host. The guest's `SYN` is answered when the host is connected, or with a reset when it is refused. Window 32 KB; what the guest does not acknowledge is sent again
  after 1, 2, 4 ... 32 seconds of the guest's time, and after eight times the connection is cut. Segments that come before their turn are not kept: the guest sends them again. Both halves close by themselves. Urgent data
  goes with the rest, and the log says so. No window scaling, selective acknowledgement or time stamps: they are not offered, so nobody uses them. 128 connections.
- **IGMP** 1, 2 and 3 tell which groups the guest's sockets join. A list of senders is not kept: all are heard.
- Packets in pieces are put together, and longer ones than 1500 bytes are cut. Wrong checksums: dropped, with a line in the log.
- IPv6, IPX and other protocols go nowhere, with a line in the log.

Nothing is lost between the network and the chip: frames wait, up to 64 before the host's sockets are left alone, until the game has made room in its ring.

## The adapter

A command of two bytes names a register of the adapter, one of four bytes (first bit set) a register or the packet memory of the chip; bytes follow until the device is let go. The registers of the chip and what they do are
those of the public data sheet of the MX98728EC, the sibling of the MX98730EC that is inside. Written after it: the receive ring with its pointers and both ways to send (FIFO and `ST1`; packets in memory and `ST0`), the
ports, the internal loopback, the filter by address, group and broadcast, one interrupt for several packets, the software reset, the time that a frame is on a cable of 100 Mbit/s.

Where it differs from the console, or where nobody knows:

- **The adapter's own registers** (`shim.cpp`) are in no document. They are what the drivers do with them, seen from the other side. A register that no driver of libogc touches: 0, and a
  line in the log.
- **The question.** The adapter asks once after each reset, a millisecond after the driver has written the start register; when exactly the real one does it is not known. A wrong answer is told to the driver and to the log, and the
  adapter goes on working; what the real one does then is not known either.
- **The chip's bit in the adapter's status** is the level of the chip's interrupt, not an edge. A driver that acknowledges the adapter first and the chip second gets one call more than needed, and never one less.
- **A full ring** loses nothing: the next frame waits outside. Frames are only counted as lost (`MPC`, `RBFI`) when they are longer than the whole ring.
- **Registers 53 to FF** that the data sheet does not have keep what is written and do nothing. The link is always there: 100 Mbit/s, both ways at once.
- The EEPROM port gives nothing but the address, on the command to load it again. The timer (`DINTVAL`), the test registers, the counters of fragments and of packets keep what is written.

## The cable

| Command | Bytes there | Bytes back |
|---|---|---|
| `FF` reset, `00` status | 1 | `00 04`, `JOYSTAT` |
| `14` read | 1 | the four bytes of `JOY_TRANS`, lowest first; `JOYSTAT` |
| `15` write | 1 and the four bytes of `JOY_RECV`, lowest first | `JOYSTAT` |

Another command, or one that is too short, gets no answer and a line in the log. The hardware's own polling gets none either: it asks with a controller's command.

**What the other end has to offer** (`JoyBus::exchange`), so that a game of the Game Boy Advance notices what it notices there; for the `gba` console, in its own registers:

1. 0 bytes unless the console runs and `RCNT` has its link port in JOY bus mode (bits 14 and 15 set).
2. `FF`: `JOYCNT` bit 0 is set. `15`: the word goes to `JOY_RECV`, bit 1 of `JOYSTAT` ("received") and of `JOYCNT` are set; reading `JOY_RECV` clears the bit of `JOYSTAT`. `14`: the word comes from `JOY_TRANS`, whose
   writing had set bit 3 of `JOYSTAT` ("to send"); the reply still shows that bit, then it is cleared, and `JOYCNT` bit 2 is set. `00` changes nothing.
3. After `FF`, `14` and `15` the serial interrupt, if `JOYCNT` bit 6 allows it. The game clears the bits of `JOYCNT` by writing 1. Bits 4 and 5 of `JOYSTAT` are the game's own.
4. Both consoles have to have come to the same moment: before `exchange` returns, the other end runs up to the time of the asking one.

**Time.** A `SiDevice` has none. `gba_cable_ticks()` says how long an exchange is on the cable (200,000 bits a second one way, 250,000 the other, a stop after each); the serial interface should end its transfer after that.
A program that is sent to the Game Boy Advance over the cable goes through the same four commands; what the boot ROM does with them is the matter of the `gba` side.

## Tests

`tests/legacy/gamecube/net`. All of them write frames, or bytes of the expansion interface, by hand.

| | |
|---|---|
| `test_adapter`, `test_transmit`, `test_receive` | the adapter with the test at the other end of its cable: registers, the question (against numbers worked out elsewhere), the ring over its end and full, filter, FIFO, chains in memory |
| `test_place`, `test_usernet` | addresses; ARP, DHCP, echoes, names, pieces, groups |
| `test_udp`, `test_tcp` | against sockets on the loopback: sizes, ports, both ways to begin and to end a connection, resets, 300 KB each way, what is lost, closed windows |
| `test_reach` | nothing leaves with the default reach, and what the guest hears instead |
| `test_local_network` | broadcasts and a group in the host's own network, with a socket of the same machine as the other player. It sends a few packets into that network, so it runs only on GitHub's machines or with `NUE_TEST_LOCAL_NETWORK` set |
| `test_broadband` | the whole, driven as a driver does it: start, question, DHCP, datagrams |
| `test_cable` | with a pretended Game Boy Advance |

Those with sockets skip (77) where a machine has no loopback network.

They run in CI on Linux x64 and ARM64 and on Windows x64; for Android ARM64 everything is only compiled.

What no test has seen: a game, a console, another machine in the local network, anything on the Internet, a Game Boy Advance.
