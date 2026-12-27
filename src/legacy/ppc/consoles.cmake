# The PowerPC consoles of docs/ROADMAP.md, step 5: PlayStation 3, Wii U, Wii and GameCube. The root CMakeLists.txt reads this file. Every module is off by default;
# one that is on brings what it needs with it. cmake/modules.cmake has the functions, README.md the picture.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/modules.cmake")
set(NUE_PPC_MODULES "")

# ---- shared by several consoles
nue_ppc_module(ppc ppc "PowerPC family: the static recompiler nue_ppc_recomp and what its code needs to run (src/legacy/ppc); needs clang and a 64-bit host")
nue_ppc_module(cell_spu cell_spu "SPUs of the Cell processor: the static recompiler nue_spu_recomp, an interpreter and what its code needs to run (src/legacy/cell_spu)")
nue_ppc_module(spirv_kit spirv_kit "SPIR-V writer for shaders made at run time, and an evaluator to test them without a graphics card (src/legacy/spirv_kit)")
nue_ppc_module(host_sockets host_sockets "Sockets, names and HTTP of this machine for the network modules of the consoles; a place for the port's TLS (src/legacy/host_sockets)")
nue_ppc_module(host_sound host_sound "From a console's sound to NUE's mixer: two clocks kept together (src/legacy/host_sound)")
nue_ppc_module(host_video host_video "The place where a port plugs in a decoder of H.264 or MPEG-2, and black pictures without one (src/legacy/host_video)")
nue_ppc_module(atrac atrac "ATRAC3plus and ATRAC3 decoders of PlayStation 3 and PSP (src/legacy/atrac)")
nue_ppc_module(dol_loader dol/loader "Executables, modules and discs of GameCube and Wii (src/legacy/dol/loader)" NEEDS ppc)
nue_ppc_module(dol_bridge dol/bridge "GameCube and Wii: memory, device bus, interrupts, clock and guest threads for recompiled code (src/legacy/dol/bridge)" NEEDS ppc dol_loader)
nue_ppc_module(dol_system dol/system "GameCube and Wii: processor, video, expansion interface and its devices (src/legacy/dol/system)" NEEDS dol_bridge)
nue_ppc_module(dol_gfx dol/gfx "GX, the graphics of GameCube and Wii: command stream, vertices, textures, TEV shaders (src/legacy/dol/gfx)" NEEDS dol_bridge spirv_kit d3d11x)
nue_ppc_module(dol_audio dol/audio "GameCube and Wii: audio interface, DSP and its microcodes, ARAM (src/legacy/dol/audio)" NEEDS dol_bridge host_sound)
nue_ppc_module(dol_input dol/input "GameCube and Wii: serial interface and its controllers (src/legacy/dol/input)" NEEDS dol_bridge)

# ---- PlayStation 3
nue_ppc_module(ps3_loader ps3/loader "PlayStation 3: ELF, debug SELF, PRX, PARAM.SFO (src/legacy/ps3/loader)" NEEDS ppc)
nue_ppc_module(ps3_bridge ps3/bridge "PlayStation 3: memory, imports by hash, system call entry, threads, descriptors (src/legacy/ps3/bridge)" NEEDS ppc ps3_loader)
nue_ppc_module(ps3_system ps3/system "PlayStation 3: lv2 kernel and the system libraries (src/legacy/ps3/system)" NEEDS ps3_bridge host_video)
nue_ppc_module(ps3_spu ps3/spu "PlayStation 3: SPU threads, channels, DMA, raw SPUs (src/legacy/ps3/spu)" NEEDS ps3_bridge ps3_system cell_spu)
nue_ppc_module(ps3_spurs ps3/spurs "PlayStation 3: SPURS, the job system of the firmware, written for NUE (src/legacy/ps3/spurs)" NEEDS ps3_spu)
nue_ppc_module(ps3_gfx ps3/gfx "PlayStation 3: RSX and cellGcm (src/legacy/ps3/gfx)" NEEDS ps3_bridge spirv_kit d3d11x)
nue_ppc_module(ps3_audio ps3/audio "PlayStation 3: cellAudio, cellAdec and cellAtrac (src/legacy/ps3/audio)" NEEDS ps3_bridge host_sound atrac)
nue_ppc_module(ps3_input ps3/input "PlayStation 3: cellPad, keyboard, mouse (src/legacy/ps3/input)" NEEDS ps3_bridge)
nue_ppc_module(ps3_net ps3/net "PlayStation 3: sockets, cellNetCtl, NP (src/legacy/ps3/net)" NEEDS ps3_bridge host_sockets)

# ---- Wii U
nue_ppc_module(wiiu_loader wiiu/loader "Wii U: RPX and RPL (src/legacy/wiiu/loader)" NEEDS ppc)
nue_ppc_module(wiiu_bridge wiiu/bridge "Wii U: memory, imports by name, cores and guest threads (src/legacy/wiiu/bridge)" NEEDS ppc wiiu_loader)
nue_ppc_module(wiiu_system wiiu/system "Wii U: coreinit and the system libraries (src/legacy/wiiu/system)" NEEDS wiiu_bridge host_video)
nue_ppc_module(wiiu_gfx wiiu/gfx "Wii U: GX2 over a command processor for its GPU (src/legacy/wiiu/gfx)" NEEDS wiiu_bridge spirv_kit d3d11x)
nue_ppc_module(wiiu_audio wiiu/audio "Wii U: AX, snd_core and snd_user (src/legacy/wiiu/audio)" NEEDS wiiu_bridge host_sound)
nue_ppc_module(wiiu_input wiiu/input "Wii U: vpad and padscore (src/legacy/wiiu/input)" NEEDS wiiu_bridge)
nue_ppc_module(wiiu_net wiiu/net "Wii U: nsysnet and the connection libraries (src/legacy/wiiu/net)" NEEDS wiiu_bridge host_sockets)

# ---- Wii
nue_ppc_module(wii_loader wii/loader "Wii: extracted discs and the state the console's start leaves (src/legacy/wii/loader)" NEEDS dol_loader)
nue_ppc_module(wii_bridge wii/bridge "Wii: its memory map, Hollywood's registers and the calls to IOS (src/legacy/wii/bridge)" NEEDS dol_bridge wii_loader)
nue_ppc_module(wii_system wii/system "Wii: the devices of IOS: files, disc, titles, power, settings (src/legacy/wii/system)" NEEDS wii_bridge dol_system)
nue_ppc_module(wii_gfx wii/gfx "Wii: GX on this console's registers and memory (src/legacy/wii/gfx)" NEEDS wii_bridge dol_gfx)
nue_ppc_module(wii_audio wii/audio "Wii: the audio microcodes of this console and the remote's speaker (src/legacy/wii/audio)" NEEDS wii_bridge dol_audio)
nue_ppc_module(wii_input wii/input "Wii: remotes over their Bluetooth module, and GameCube controllers (src/legacy/wii/input)" NEEDS wii_bridge dol_input)
nue_ppc_module(wii_net wii/net "Wii: sockets and network devices of IOS (src/legacy/wii/net)" NEEDS wii_bridge host_sockets)

# ---- GameCube
nue_ppc_module(gamecube_loader gamecube/loader "GameCube: discs and the state the console's start leaves (src/legacy/gamecube/loader)" NEEDS dol_loader)
nue_ppc_module(gamecube_bridge gamecube/bridge "GameCube: its memory map and registers (src/legacy/gamecube/bridge)" NEEDS dol_bridge gamecube_loader)
nue_ppc_module(gamecube_system gamecube/system "GameCube: disc drive and memory cards (src/legacy/gamecube/system)" NEEDS gamecube_bridge dol_system)
nue_ppc_module(gamecube_gfx gamecube/gfx "GameCube: GX on this console's registers and memory (src/legacy/gamecube/gfx)" NEEDS gamecube_bridge dol_gfx)
nue_ppc_module(gamecube_audio gamecube/audio "GameCube: the audio microcodes of this console and disc streaming (src/legacy/gamecube/audio)" NEEDS gamecube_bridge dol_audio)
nue_ppc_module(gamecube_input gamecube/input "GameCube: its controllers (src/legacy/gamecube/input)" NEEDS gamecube_bridge dol_input)
nue_ppc_module(gamecube_net gamecube/net "GameCube: Broadband Adapter and the Game Boy Advance cable (src/legacy/gamecube/net)" NEEDS gamecube_bridge dol_system dol_input host_sockets)

# ---- a whole console: the modules above put together in one call, and the tests that run a program from its file to its last picture
nue_ppc_module(ps3_console ps3/console "PlayStation 3, all of it (src/legacy/ps3/console)" NEEDS ps3_loader ps3_bridge ps3_system ps3_spu ps3_spurs ps3_gfx ps3_audio ps3_input ps3_net)
nue_ppc_module(wiiu_console wiiu/console "Wii U, all of it (src/legacy/wiiu/console)" NEEDS wiiu_loader wiiu_bridge wiiu_system wiiu_gfx wiiu_audio wiiu_input wiiu_net)
nue_ppc_module(wii_console wii/console "Wii, all of it (src/legacy/wii/console)" NEEDS wii_loader wii_bridge wii_system wii_gfx wii_audio wii_input wii_net)
nue_ppc_module(gamecube_console gamecube/console "GameCube, all of it (src/legacy/gamecube/console)" NEEDS gamecube_loader gamecube_bridge gamecube_system gamecube_gfx gamecube_audio gamecube_input gamecube_net)

nue_ppc_add_modules()
