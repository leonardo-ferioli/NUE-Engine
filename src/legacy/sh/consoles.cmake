# The modules of the consoles with a SuperH processor (docs/ROADMAP.md, step 9): Dreamcast and Saturn, and what they share. Read by the root CMakeLists.txt after the MIPS consoles, whose file declares the
# modules that name no console and serve these too: raster, raster_bgfx, disc, host_sound, host_sockets. Everything is OFF by default; a module that is ON brings the modules it depends on and nothing else.
# NUE_WITH_LEGACY_DREAMCAST and _SATURN are a console with all its parts. The Game Boy and the Color are in src/legacy/sm83/consoles.cmake.
include("${CMAKE_CURRENT_LIST_DIR}/../mips/cmake/NueLegacyModules.cmake")

# ---- shared
nue_legacy_declare(machine machine "guest time, devices and the bus of the consoles that have no system to call")
nue_legacy_declare(sh sh "the SuperH recompiler (nue_sh_recomp) and what its code needs at run time" DEPENDS machine)
nue_legacy_declare(sh_interp sh/interp "an interpreter of SuperH guest code, the reference of the recompiler's tests" DEPENDS sh)
nue_legacy_declare(m68k m68k "a Motorola 68000 that interprets: the sound processor of the Saturn")
nue_legacy_declare(chd chd "compressed disc images (.chd)" DEPENDS disc)

# ---- Dreamcast
nue_legacy_declare(dreamcast_loader dreamcast/loader "the loader of Dreamcast discs and programs" DEPENDS machine sh disc)
nue_legacy_declare(dreamcast_bridge dreamcast/bridge "the bridge of recompiled Dreamcast programs" DEPENDS sh)
nue_legacy_declare(dreamcast_system dreamcast/system "the Dreamcast's boot ROM services, system bus, on-chip devices and disc drive" DEPENDS dreamcast_bridge)
nue_legacy_declare(dreamcast_gfx dreamcast/gfx "the Dreamcast's PowerVR2" DEPENDS machine raster)
nue_legacy_declare(dreamcast_arm7 dreamcast/arm7 "the ARM processor of the Dreamcast's sound chip, for a game's own sound driver" DEPENDS machine)
nue_legacy_declare(dreamcast_audio dreamcast/audio "the Dreamcast's sound chip" DEPENDS machine dreamcast_arm7 host_sound)
nue_legacy_declare(dreamcast_input dreamcast/input "the Dreamcast's controllers, memory units and other devices" DEPENDS machine)
nue_legacy_declare(dreamcast_net dreamcast/net "the Dreamcast's modem, network adapters and serial link" DEPENDS machine host_sockets)

# ---- Saturn
nue_legacy_declare(saturn_loader saturn/loader "the loader of Saturn discs and programs" DEPENDS machine sh disc)
nue_legacy_declare(saturn_bridge saturn/bridge "the bridge of recompiled Saturn programs, for both processors" DEPENDS sh)
nue_legacy_declare(saturn_system saturn/system "the Saturn's BIOS services, system control unit, system manager, on-chip devices and CD block" DEPENDS saturn_bridge)
nue_legacy_declare(saturn_gfx saturn/gfx "the Saturn's two picture processors, VDP1 and VDP2" DEPENDS machine raster)
nue_legacy_declare(saturn_audio saturn/audio "the Saturn's sound chip and the 68000 that drives it" DEPENDS machine m68k host_sound)
nue_legacy_declare(saturn_input saturn/input "the Saturn's controllers" DEPENDS machine)
nue_legacy_declare(saturn_net saturn/net "the Saturn's link cable and modem" DEPENDS machine host_sockets)

nue_legacy_add(machine sh sh_interp m68k chd)
nue_legacy_console(dreamcast "Dreamcast" loader bridge system gfx arm7 audio input net)
nue_legacy_console(saturn "Saturn" loader bridge system gfx audio input net)
