# Andrew Church's processor tests, assembled where CMake finds a GNU assembler for PowerPC (Debian and Ubuntu: binutils-powerpc-linux-gnu) and skipped elsewhere.
# README.md of this folder says what they are and what the switches mean.
# One assembler does for both kinds of processor: -a64 makes the one for 32 bits write objects of 64. Ubuntu's archive for ARM64 has no other.
set(here "${CMAKE_CURRENT_LIST_DIR}")
find_program(NUE_PPC_AS NAMES powerpc-linux-gnu-as powerpc64-linux-gnu-as powerpc-eabi-as)
mark_as_advanced(NUE_PPC_AS)

# nue_ppc_church(<name> <32 or 64> <source> <options.toml> <define> [<switch>=<value>...])
function(nue_ppc_church name bits source options define)
    if(NOT TARGET nue_ppc_recomp)
        return()
    endif()
    set(test nue_test_legacy_ppc_achurch_${name})
    if(NOT NUE_PPC_AS)
        nue_ppc_test(${test} "${here}/skip.cpp")
        return()
    endif()
    set(object "${CMAKE_CURRENT_BINARY_DIR}/${test}.o")
    set(switches -a${bits})
    foreach(switch IN LISTS ARGN)
        list(APPEND switches --defsym ${switch})
    endforeach()
    add_custom_command(OUTPUT "${object}" COMMAND "${NUE_PPC_AS}" ${switches} -o "${object}" "${here}/${source}" DEPENDS "${here}/${source}" COMMENT "${test}: assembling ${source}" VERBATIM)
    add_custom_target(${test}_object DEPENDS "${object}")
    nue_ppc_guest_test(${test} GUEST "${here}/make.cpp" TEST "${here}/run.cpp" OPTIONS "${here}/${options}" LINK nue_ppc_tools)
    foreach(target ${test} ${test}_make)
        target_compile_definitions(${target} PRIVATE ${define}=1 "CHURCH_OBJECT=\"${object}\"" "CHURCH_KNOWN=\"achurch/known_${name}.inc\"")
        add_dependencies(${target} ${test}_object)
    endforeach()
    # One function of twenty thousand instructions and a switch over some thousand places. clang took eight minutes over the four of them with -O1. The other tests run
    # the same instructions as the optimiser leaves them.
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/${test}.guest/code/guest.0.cpp" APPEND PROPERTY COMPILE_OPTIONS "-O0")
endfunction()

nue_ppc_church(espresso 32 ppc750cl.s options.toml CHURCH_ESPRESSO IGNORE_FPSCR_STATE=1 TEST_RECIPROCAL_TABLES=1 HAVE_UGQR=1)
nue_ppc_church(broadway 32 ppc750cl.s exact.toml CHURCH_BROADWAY IGNORE_FPSCR_STATE=1 TEST_RECIPROCAL_TABLES=1 CAN_SET_GQR=1)
nue_ppc_church(cell 64 cell-ppu.s options.toml CHURCH_CELL)
nue_ppc_church(cell_exact 64 cell-ppu.s exact.toml CHURCH_CELL)
