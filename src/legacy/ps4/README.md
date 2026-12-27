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
    ps4::load_module(eboot.data(), eboot.size(), {"/app0/eboot.bin", &eboot_module}, &error);              // and every module the title loads by name while it runs
    ps4::link_modules(&error);
    ps4::start_title({});
    for (int code; !ps4::wait_title(0, &code);) { nue_pump_events(); /* and show the picture */ }
}
```

## Which part answers for which library

A library has one owner, so that no two parts give a title two answers. A name of `libkernel` is in the folder of its subject; the same function can be under several libraries.

| Libraries of the console | Folder |
|---|---|
| `libkernel`, `libScePosix`, and the same functions under `libkernel_unity`, `libkernel_exception`, `libkernel_dmem_aliasing2`, `libkernel_cpumode_platform` | `system/` by subject: `memory/`, `threads/`, `sync/`, `files/`, `process/`, `exceptions/`, `time/`; sockets: `net/socket/` |
| `libSceSysmodule`, `libSceRandom`, `libSceCoredump`, `libSceOpenPsId` | `system/process/` |
| `libSceRtc` | `system/time/` |
| `libSceFiber`, `libSceUlt`, `libSceJobManager` | `system/fiber/` |
| `libSceLibcInternal` | `system/libc/` |
| `libSceUserService`, `libSceSystemService`, `libSceSysUtil` | `system/service/` |
| `libSceAppContent`, `libScePlayGo`, `libSceScreenShot`, `libSceVideoRecording`, `libSceGameLiveStreaming`, `libSceSharePlay`, `libSceRemoteplay`, `libSceContentExport`, `libSceContentSearch`, `libSceUsbd`, `libSceCamera`, `libSceHmd`, `libSceHmdSetupDialog`, `libSceVrTracker`, `libSceSystemGesture`, `libSceIduUtil`, `libScePerf`, `libSceRazorCpu`, `libSceDiscMap`, `libSceCompanionHttpd`, `libSceCompanionUtil`, `libSceMusicPlayerService`, `libSceGameCustomDataDialog` | `system/app/` |
| `libSceSaveData`, `libSceSaveDataDialog` | `system/save_data/` |
| `libSceCommonDialog`, `libSceMsgDialog`, `libSceErrorDialog`, `libSceIme`, `libSceImeDialog`, `libSceWebBrowserDialog`, `libSceSigninDialog`, `libSceLoginDialog` | `system/dialogs/` |
| `libSceAvPlayer`, `libSceVideodec`, `libSceVideodec2`, `libScePngDec`, `libScePngEnc`, `libSceJpegDec`, `libSceJpegEnc`, `libSceZlib` | `system/media/` |
| `libSceFont`, `libSceFontFt`, `libSceFreeTypeOt` | `system/font/` |
| `libSceVideoOut` | `gfx/video/` |
| `libSceGnmDriver`, `libSceRazorGpu...` | `gfx/driver/` |
| `libSceAudioOut`, `libSceAudioIn`, `libSceVoice`, `libSceVoiceQoS` | `audio/out/` |
| `libSceAjm`, `libSceAudiodec` | `audio/ajm/` |
| `libSceNgs2` | `audio/ngs2/` |
| `libSceAudio3d` | `audio/audio3d/` |
| `libScePad`, `libScePadTracker`, `libSceMove`, `libSceMoveTracker` | `input/pad/` |
| `libSceMouse`, `libSceKeyboard`, `libSceDbgKeyboard` | `input/desktop/` |
| `libSceNet`, POSIX sockets | `net/socket/` |
| `libSceNetCtl`, `libSceNetCtlApDialogIpcInt` | `net/control/` |
| `libSceHttp`, `libSceHttp2`, `libSceSsl`, `libSceSsl2` | `net/http/` |
| `libSceNp*` with their dialogs, `libSceInvitationDialog`, `libSceRudp` | `net/online/` |

Nobody has `libSceJson`, `libSceJson2` and `libSceXml` (C++ libraries, by mangled name) yet; `libSceFios2`, `libc` and the middleware are the title's own files and are recompiled with it.

NUE decrypts nothing and has no keys: the project that ports a game brings its files decrypted. Origins and licences: [docs/THIRD_PARTY_PS4.md](../../../docs/THIRD_PARTY_PS4.md).
