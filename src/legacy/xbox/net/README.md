# legacy_xbox_net: the network controller

A model of the console's Ethernet controller. TCP/IP and the secure link between consoles are part of the game: what arrives here are registers and descriptor
rings. Option `NUE_WITH_LEGACY_XBOX_NET`, target `nue::legacy_xbox_net`; it needs neither the bridge nor the kernel.

## Coverage

Missing: everything but the interface and the state of a cable that is not plugged in.
