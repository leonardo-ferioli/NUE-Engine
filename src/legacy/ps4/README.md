# PlayStation 4

A title recompiled from x86-64 by [`nue_x64_recomp`](../x64/README.md) finds here the console it was written for. Each part is a module with its own option, library, tests and
README; switching one on brings what it stands on and nothing else.

| Module | Option `NUE_WITH_LEGACY_PS4_...` | Target `nue::legacy_ps4_...` | Stands on |
|---|---|---|---|
| [loader](loader/README.md) | `LOADER` | `loader` | `nue::nue` |
| [bridge](bridge/README.md) | `BRIDGE` | `bridge` | loader, `nue::legacy_x64` |
| [system](system/README.md) | `SYSTEM` | `system` | bridge |
| [graphics](gfx/README.md) | `GFX` | `gfx`, `gcn` | bridge, `nue::legacy_d3d11x` |
| [audio](audio/README.md) | `AUDIO` | `audio` | bridge, `nue::audio` |
| [input](input/README.md) | `INPUT` | `input` | bridge |
| [network](net/README.md) | `NET` | `net` | bridge |

The modules above the bridge do not know each other. What they need of one another (event queues, the title's clock, paths, `errno`) goes through `services()` of the bridge
(`include/nue_legacy/ps4/bridge/services.hpp`), which the system layer fills in.

## A host program

```cpp
#include "eboot.h"                                   // written by nue_x64_recomp
#include "libc.h"
#include "nue_legacy/ps4/bridge/host_program.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/system/system.hpp"
namespace ps4 = nue::legacy::ps4;
NUE_PS4_HOST_PROGRAM()

int main() {
    // nue_init, a window, and what each part needs of the machine: the headers of the modules say
    ps4::add_system({.roots = {{"/app0", "data:", false}}});
    ps4::add_graphics({.gpu = gpu.get()});
    ps4::add_audio();
    ps4::add_input({.input = services.input.get()});
    ps4::add_network();
    std::string error;
    ps4::load_module(libc.data(), libc.size(), {"/app0/sce_module/libc.prx", &libc_module}, &error);       // decrypted files, from the port's own copy of the game
    ps4::load_module(eboot.data(), eboot.size(), {"/app0/eboot.bin", &eboot_module}, &error);
    ps4::link_modules(&error);
    ps4::start_title({});
    for (int code; !ps4::wait_title(0, &code);) { nue_pump_events(); /* and show the picture */ }
}
```

NUE decrypts nothing and has no keys: the project that ports a game brings its files decrypted. Origins and licences: [docs/THIRD_PARTY_PS4.md](../../../docs/THIRD_PARTY_PS4.md).
