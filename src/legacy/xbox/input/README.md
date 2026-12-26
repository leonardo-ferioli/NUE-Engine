# legacy_xbox_input: the USB controllers and their pads

A model of the console's two OHCI controllers with gamepads plugged in. The controller driver is part of the game: what arrives here are registers and transfer
descriptors in memory. Option `NUE_WITH_LEGACY_XBOX_INPUT`, target `nue::legacy_xbox_input`; it needs neither the bridge nor the kernel.

## Coverage

Missing: everything but the interface.
