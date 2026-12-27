# The modules of the consoles with a MIPS processor (docs/ROADMAP.md, step 7) and the ones they share. Read by the root CMakeLists.txt. Everything is OFF by default; a module that is ON brings the
# modules it depends on and nothing else. NUE_WITH_LEGACY_PS1, _PS2, _PSP and _N64 are a console with all its parts.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueLegacyModules.cmake")

# ---- shared
nue_legacy_declare(mips mips "the MIPS recompiler (nue_mips_recomp) and what its code needs at run time")
nue_legacy_declare(mips_interp mips/interp "an interpreter of MIPS guest code, the reference of the recompiler's tests" DEPENDS mips)
nue_legacy_declare(raster raster "the renderer that the command streams of older consoles draw through, with its null device")
nue_legacy_declare(raster_bgfx raster/bgfx "the output of that renderer over NUE's bgfx; needs third_party/nue_bgfx" DEPENDS raster)
nue_legacy_declare(spu spu "the voices, envelopes and reverb that the sound of PlayStation, PlayStation 2 and PSP is made of")
nue_legacy_declare(disc disc "disc images (iso, bin/cue, cso) and their ISO 9660 file system")
nue_legacy_declare(host_sound host_sound "the way from a console's sound to NUE's mixer, with its two clocks kept together")
nue_legacy_declare(host_sockets host_sockets "sockets, names and HTTP of this machine for the network modules of the consoles")

# ---- PlayStation
nue_legacy_declare(ps1_loader ps1/loader "the loader of PlayStation programs" DEPENDS mips disc)
nue_legacy_declare(ps1_gte ps1/gte "the PlayStation's geometry engine")
nue_legacy_declare(ps1_bridge ps1/bridge "the bridge of recompiled PlayStation programs" DEPENDS mips ps1_gte)
nue_legacy_declare(ps1_system ps1/system "the PlayStation's kernel, DMA, timers, disc drive and film decoder" DEPENDS ps1_bridge ps1_loader)
nue_legacy_declare(ps1_gfx ps1/gfx "the PlayStation's GPU" DEPENDS mips raster)
nue_legacy_declare(ps1_audio ps1/audio "the PlayStation's sound processor and disc audio" DEPENDS mips spu host_sound)
nue_legacy_declare(ps1_input ps1/input "the PlayStation's controllers and memory cards" DEPENDS mips)
nue_legacy_declare(ps1_net ps1/net "the PlayStation's link cable" DEPENDS mips host_sockets)

# ---- PlayStation 2
nue_legacy_declare(ps2_loader ps2/loader "the loader of PlayStation 2 programs and I/O modules" DEPENDS mips disc)
nue_legacy_declare(ps2_bridge ps2/bridge "the bridge of recompiled PlayStation 2 programs, for both processors" DEPENDS mips)
nue_legacy_declare(ps2_vu ps2/vu "the PlayStation 2's vector units" DEPENDS mips)
nue_legacy_declare(ps2_vu_recomp ps2/vu_recomp "the static recompiler of vector unit programs (nue_ps2_vu_recomp)" DEPENDS ps2_vu)
nue_legacy_declare(ps2_system ps2/system "the PlayStation 2's kernel, DMA, timers, the link to the I/O processor and its services" DEPENDS ps2_bridge ps2_loader)
nue_legacy_declare(ps2_iop ps2/iop "the kernel of the PlayStation 2's I/O processor, for the modules a game brings" DEPENDS ps2_bridge ps2_loader)
nue_legacy_declare(ps2_gfx ps2/gfx "the PlayStation 2's graphics: VIF, GIF and GS" DEPENDS ps2_vu raster)
nue_legacy_declare(ps2_audio ps2/audio "the PlayStation 2's sound: SPU2 and its library" DEPENDS mips spu host_sound)
nue_legacy_declare(ps2_input ps2/input "the PlayStation 2's controllers and memory cards" DEPENDS mips)
nue_legacy_declare(ps2_net ps2/net "the PlayStation 2's network, i.LINK and USB" DEPENDS mips host_sockets)

# ---- PSP
nue_legacy_declare(psp_loader psp/loader "the loader of PSP programs (PBP, PRX)" DEPENDS mips)
nue_legacy_declare(psp_bridge psp/bridge "the bridge of recompiled PSP programs" DEPENDS mips)
nue_legacy_declare(psp_system psp/system "the PSP's kernel, files and utilities" DEPENDS psp_bridge psp_loader disc)
nue_legacy_declare(psp_gfx psp/gfx "the PSP's graphics: display lists and display" DEPENDS mips raster)
nue_legacy_declare(psp_audio psp/audio "the PSP's sound: channels, voices, compressed music" DEPENDS mips spu host_sound)
nue_legacy_declare(psp_media psp/media "the PSP's films, pictures and fonts" DEPENDS mips)
nue_legacy_declare(psp_input psp/input "the PSP's controls" DEPENDS mips)
nue_legacy_declare(psp_net psp/net "the PSP's wireless network" DEPENDS mips host_sockets)

# ---- Nintendo 64
nue_legacy_declare(n64_loader n64/loader "the loader of Nintendo 64 cartridge images" DEPENDS mips)
nue_legacy_declare(n64_bridge n64/bridge "the bridge of recompiled Nintendo 64 programs" DEPENDS mips)
nue_legacy_declare(n64_system n64/system "the Nintendo 64's operating system: threads, messages, timers, cartridge" DEPENDS n64_bridge n64_loader)
nue_legacy_declare(n64_rsp n64/rsp "the Nintendo 64's signal processor, which runs a game's microcode" DEPENDS mips)
nue_legacy_declare(n64_rsp_recomp n64/rsp_recomp "the static recompiler of the signal processor's microcode (nue_n64_rsp_recomp)" DEPENDS n64_rsp)
nue_legacy_declare(n64_gfx n64/gfx "the Nintendo 64's graphics: display lists and the RDP" DEPENDS mips raster)
nue_legacy_declare(n64_audio n64/audio "the Nintendo 64's sound" DEPENDS n64_rsp host_sound)
nue_legacy_declare(n64_input n64/input "the Nintendo 64's controllers, their accessories and EEPROM" DEPENDS mips)
nue_legacy_declare(n64_net n64/net "what the Nintendo 64 has of a network" DEPENDS mips)

nue_legacy_add(mips mips_interp raster raster_bgfx spu disc host_sound host_sockets)

# A console: its modules in the order they build on each other, the option that turns all of them on, and the tests of a whole program (tests/legacy/<console>/title), which need all of them.
function(nue_legacy_console id name)
    string(TOUPPER "${id}" upper)
    option(NUE_WITH_LEGACY_${upper} "Build every module of ${name} (src/legacy/${id})" OFF)
    set(all ON)
    foreach(part IN LISTS ARGN)
        if(NUE_WITH_LEGACY_${upper})
            nue_legacy_require(${id}_${part})
        else()
            nue_legacy_add(${id}_${part})
        endif()
        if(NOT TARGET nue_legacy_${id}_${part})
            set(all OFF)
        endif()
    endforeach()
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    if(all AND NUE_BUILD_TESTS AND NOT ANDROID AND NOT IOS)
        add_subdirectory("${repository}/tests/legacy/${id}/title" "${CMAKE_BINARY_DIR}/tests/legacy/${id}/title")
    endif()
endfunction()
nue_legacy_console(ps1 "PlayStation" loader gte bridge system gfx audio input net)
nue_legacy_console(ps2 "PlayStation 2" loader bridge vu vu_recomp system iop gfx audio input net)
nue_legacy_console(psp "PSP" loader bridge system gfx audio media input net)
nue_legacy_console(n64 "Nintendo 64" loader bridge rsp rsp_recomp system gfx audio input net)

nue_legacy_everything(nue_legacy_mips_everything)          # what .github/workflows/legacy-mips.yml builds
