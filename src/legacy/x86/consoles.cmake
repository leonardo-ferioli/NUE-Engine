# The x86 family of docs/ROADMAP.md, step 6: the recompiler and the modules of the Xbox. The root CMakeLists.txt reads this file. Every module is off by default; one
# that is on brings what it needs with it, without its tests. cmake/modules.cmake has the functions, README.md the picture.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/modules.cmake")
set(NUE_X86_MODULES "")

nue_x86_module(x86 x86 "32-bit x86 family: the static recompiler nue_x86_recomp and what its code needs to run (src/legacy/x86); needs clang and a 64-bit host")

# ---- Xbox. The graphics, audio, input and network modules are models of the console's chips: they need neither the processor nor the kernel.
nue_x86_module(xbox_loader xbox/loader "Xbox: executables (XBE), disc images, the tool nue_xbox_unpack (src/legacy/xbox/loader)" NEEDS x86)
nue_x86_module(xbox_bridge xbox/bridge "Xbox: memory map, kernel imports, guest threads on one processor, interrupts, device bus (src/legacy/xbox/bridge)" NEEDS x86 xbox_loader)
nue_x86_module(xbox_system xbox/system "Xbox: the kernel (src/legacy/xbox/system)" NEEDS xbox_bridge)
nue_x86_module(xbox_gfx xbox/gfx "Xbox: the graphics chip NV2A over the renderer interface of Direct3D 11.X (src/legacy/xbox/gfx)" NEEDS d3d11x)
nue_x86_module(xbox_audio xbox/audio "Xbox: the audio processor, its DSPs and AC97 (src/legacy/xbox/audio)")
nue_x86_module(xbox_input xbox/input "Xbox: the USB controllers with their pads (src/legacy/xbox/input)")
nue_x86_module(xbox_net xbox/net "Xbox: the network controller (src/legacy/xbox/net)")

nue_x86_add_modules()
