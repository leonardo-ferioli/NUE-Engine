# The ARM consoles of docs/ROADMAP.md, step 8: Switch, Nintendo 3DS, Nintendo DS and Game Boy Advance. The root CMakeLists.txt reads this file. Every module is off by
# default; one that is on brings what it needs with it. cmake/modules.cmake has the functions, README.md the picture. d3d11x, spirv_kit, host_sockets, host_sound and
# host_video are modules of other teams that these stand on.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/modules.cmake")

# ---- shared by several consoles
nue_arm_module(arm arm "ARM family: the static recompiler nue_arm_recomp and what its code needs to run (src/legacy/arm); needs clang and a 64-bit host")
nue_arm_module(arm_interp arm_interp "ARM family: an interpreter for 32-bit code that no translation covers (src/legacy/arm_interp)" NEEDS arm)
nue_arm_module(handheld handheld "Packed data and BIOS arithmetic that Game Boy Advance, Nintendo DS and Nintendo 3DS share (src/legacy/handheld)")
nue_arm_module(tile2d tile2d "The 2D engine of Game Boy Advance and Nintendo DS, one line at a time (src/legacy/tile2d)")
nue_arm_module(lcd lcd "Finished pictures of handhelds on the screen: layouts, scale, panel colours (src/legacy/lcd)" NEEDS d3d11x)

# ---- Switch
nue_arm_module(switch_loader switch/loader "Switch: NSO, NRO, NPDM, symbols and relocations (src/legacy/switch/loader)" NEEDS arm)
nue_arm_module(switch_bridge switch/bridge "Switch: host functions by symbol, system calls, service messages (src/legacy/switch/bridge)" NEEDS arm switch_loader)
nue_arm_module(switch_system switch/system "Switch: kernel, start of a title, files, small services (src/legacy/switch/system)" NEEDS switch_bridge)
nue_arm_module(switch_maxwell switch/maxwell "Switch: Maxwell shader programs to SPIR-V (src/legacy/switch/maxwell)" NEEDS spirv_kit d3d11x)
nue_arm_module(switch_gfx switch/gfx "Switch: NVN (src/legacy/switch/gfx)" NEEDS d3d11x switch_maxwell)
nue_arm_module(switch_audio switch/audio "Switch: the audio renderer, plain output, Opus packets (src/legacy/switch/audio)" NEEDS host_sound)
nue_arm_module(switch_input switch/input "Switch: controllers, touch, motion, vibration (src/legacy/switch/input)")
nue_arm_module(switch_net switch/net "Switch: sockets, names, connection state (src/legacy/switch/net)" NEEDS host_sockets)
nue_arm_module(switch_movie switch/movie "Switch: the decoder class of the SDK that films go through (src/legacy/switch/movie)" NEEDS switch_bridge host_video)
nue_arm_module(switch_title switch/title "Switch: a title with every part, for a port (src/legacy/switch/title)" NEEDS switch_system switch_gfx switch_audio switch_input switch_net switch_movie)

# ---- Nintendo 3DS
nue_arm_module(n3ds_loader n3ds/loader "Nintendo 3DS: NCSD, CIA, NCCH, 3DSX, RomFS, CRO (src/legacy/n3ds/loader)" NEEDS arm handheld)
nue_arm_module(n3ds_bridge n3ds/bridge "Nintendo 3DS: address space, guest threads, system call entry (src/legacy/n3ds/bridge)" NEEDS arm n3ds_loader)
nue_arm_module(n3ds_system n3ds/system "Nintendo 3DS: kernel, services, applets, modules loaded at run time (src/legacy/n3ds/system)" NEEDS n3ds_bridge)
nue_arm_module(n3ds_gfx n3ds/gfx "Nintendo 3DS: the PICA200 and its transfers (src/legacy/n3ds/gfx)" NEEDS d3d11x spirv_kit)
nue_arm_module(n3ds_audio n3ds/audio "Nintendo 3DS: the audio DSP as its firmware behaves, and CSND (src/legacy/n3ds/audio)")
nue_arm_module(n3ds_input n3ds/input "Nintendo 3DS: buttons, circle pads, touch, motion (src/legacy/n3ds/input)")
nue_arm_module(n3ds_net n3ds/net "Nintendo 3DS: sockets and connection state (src/legacy/n3ds/net)" NEEDS host_sockets)
nue_arm_module(n3ds_title n3ds/title "Nintendo 3DS: a title with every part, for a port (src/legacy/n3ds/title)" NEEDS n3ds_system n3ds_gfx n3ds_audio n3ds_input n3ds_net host_sound)

# ---- Nintendo DS
nue_arm_module(nds_loader nds/loader "Nintendo DS: card images, both programs, overlays, file tables (src/legacy/nds/loader)" NEEDS arm handheld)
nue_arm_module(nds_bridge nds/bridge "Nintendo DS: two processors over one set of memories, clock, interrupts (src/legacy/nds/bridge)" NEEDS arm nds_loader)
nue_arm_module(nds_system nds/system "Nintendo DS: BIOS calls, timers, DMA, card, saves, serial devices (src/legacy/nds/system)" NEEDS nds_bridge handheld)
nue_arm_module(nds_gfx nds/gfx "Nintendo DS: video banks, 2D engines, 3D engine, capture (src/legacy/nds/gfx)" NEEDS tile2d)
nue_arm_module(nds_audio nds/audio "Nintendo DS: the sound unit (src/legacy/nds/audio)")
nue_arm_module(nds_input nds/input "Nintendo DS: keys, touch panel, microphone, lid (src/legacy/nds/input)")
nue_arm_module(nds_net nds/net "Nintendo DS: the wireless chip (src/legacy/nds/net)")
nue_arm_module(nds_title nds/title "Nintendo DS: a title with every part, for a port (src/legacy/nds/title)" NEEDS nds_system nds_gfx nds_audio nds_input nds_net lcd host_sound)

# ---- Game Boy Advance
nue_arm_module(gba_loader gba/loader "Game Boy Advance: cartridge images (src/legacy/gba/loader)" NEEDS arm)
nue_arm_module(gba_bridge gba/bridge "Game Boy Advance: memory map, clock, interrupts (src/legacy/gba/bridge)" NEEDS arm gba_loader)
nue_arm_module(gba_system gba/system "Game Boy Advance: registers, timers, DMA, BIOS calls, saves (src/legacy/gba/system)" NEEDS gba_bridge handheld)
nue_arm_module(gba_gfx gba/gfx "Game Boy Advance: the picture unit (src/legacy/gba/gfx)" NEEDS tile2d)
nue_arm_module(gba_audio gba/audio "Game Boy Advance: tone channels and sample FIFOs (src/legacy/gba/audio)")
nue_arm_module(gba_input gba/input "Game Boy Advance: keys and the sensors in cartridges (src/legacy/gba/input)")
nue_arm_module(gba_net gba/net "Game Boy Advance: the serial port (src/legacy/gba/net)")
nue_arm_module(gba_title gba/title "Game Boy Advance: a title with every part, for a port (src/legacy/gba/title)" NEEDS gba_system gba_gfx gba_audio gba_input gba_net lcd host_sound)

nue_arm_add_modules()
