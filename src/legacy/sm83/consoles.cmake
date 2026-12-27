# The modules of the Game Boy and the Game Boy Color (docs/ROADMAP.md, step 9), and what they share. Read by the root CMakeLists.txt after src/legacy/sh/consoles.cmake, which declares `machine`. Everything is OFF
# by default; a module that is ON brings the modules it depends on and nothing else. NUE_WITH_LEGACY_GB and _GBC are a console with all its parts. The Color is the original with more registers: each of its modules
# stands on the one of the same name.
include("${CMAKE_CURRENT_LIST_DIR}/../mips/cmake/NueLegacyModules.cmake")

nue_legacy_declare(sm83 sm83 "the recompiler of the Game Boy's processor (nue_sm83_recomp), its run loop and its interpreter")

# ---- Game Boy
nue_legacy_declare(gb_loader gb/loader "the loader of Game Boy cartridge images and saves" DEPENDS machine)
nue_legacy_declare(gb_bridge gb/bridge "the bridge of recompiled Game Boy programs" DEPENDS machine sm83)
nue_legacy_declare(gb_system gb/system "the Game Boy's cartridge hardware, timer and object memory transfer" DEPENDS machine gb_loader)
nue_legacy_declare(gb_gfx gb/gfx "the Game Boy's picture" DEPENDS machine raster)
nue_legacy_declare(gb_audio gb/audio "the Game Boy's sound" DEPENDS machine host_sound)
nue_legacy_declare(gb_input gb/input "the Game Boy's buttons, motor and tilt sensor" DEPENDS machine)
nue_legacy_declare(gb_net gb/net "the Game Boy's link cable and what can be at its other end" DEPENDS machine host_sockets)

# ---- Game Boy Color
nue_legacy_declare(gbc_loader gbc/loader "the choice of the console that a cartridge runs on" DEPENDS gb_loader)
nue_legacy_declare(gbc_bridge gbc/bridge "the bridge of recompiled Game Boy Color programs" DEPENDS gb_bridge)
nue_legacy_declare(gbc_system gbc/system "the Game Boy Color's double speed, memory banks and transfer to video memory" DEPENDS gb_system)
nue_legacy_declare(gbc_gfx gbc/gfx "the Game Boy Color's picture" DEPENDS gb_gfx)
nue_legacy_declare(gbc_audio gbc/audio "what the Game Boy Color's sound has more" DEPENDS gb_audio)
nue_legacy_declare(gbc_input gbc/input "the Game Boy Color's buttons, which are the original's" DEPENDS gb_input)
nue_legacy_declare(gbc_net gbc/net "the Game Boy Color's fast link and infrared port" DEPENDS gb_net)

nue_legacy_add(sm83)
nue_legacy_console(gb "Game Boy" loader bridge system gfx audio input net)
nue_legacy_console(gbc "Game Boy Color" loader bridge system gfx audio input net)

nue_legacy_everything(nue_legacy_sh8_everything)            # what .github/workflows/legacy-sh8.yml builds
