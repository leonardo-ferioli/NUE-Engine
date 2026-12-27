# Code in memory: the programs of trace_guests.hpp are translated twice, the second time with the trace of a run of the first translation. That is the loop "run, trace, translate again", made while the tests are built.
set(NUE_RAM_GUESTS patch over transfer border generated places)

nue_sm83_guest(sm83_ram_patch MAKER make_ram.cpp BANKS 0 1 2 3 RAM)
set(NUE_RAM_FIRST nue_guest_sm83_ram_patch)
foreach(guest IN LISTS NUE_RAM_GUESTS)
    if(NOT guest STREQUAL "patch")
        nue_sm83_guest(sm83_ram_${guest} FROM sm83_ram_patch BANKS 0 1 2 3 RAM)
        list(APPEND NUE_RAM_FIRST nue_guest_sm83_ram_${guest})
    endif()
endforeach()

nue_sm83_guest(sm83_ram_patch_again MAKER make_ram_again.cpp BANKS 0 1 2 3 RAM LINK ${NUE_RAM_FIRST})
set(NUE_TEST_LINK_ram_guests nue_guest_sm83_ram_patch_again)
foreach(guest IN LISTS NUE_RAM_GUESTS)
    if(NOT guest STREQUAL "patch")
        nue_sm83_guest(sm83_ram_${guest}_again FROM sm83_ram_patch_again BANKS 0 1 2 3 RAM)
        list(APPEND NUE_TEST_LINK_ram_guests nue_guest_sm83_ram_${guest}_again)
    endif()
endforeach()
list(APPEND NUE_TEST_LINK_ram_guests ${NUE_RAM_FIRST})
set(NUE_TEST_LINK_compare ${NUE_TEST_LINK_ram_guests})

# Every instruction in memory, with operands that change and with operands that do not.
nue_sm83_guest(sm83_ram_each FROM sm83_ram_patch BANKS 0 RAM)
set(NUE_TEST_LINK_ram_each nue_guest_sm83_ram_each)

# Programs made by chance that are rewritten while they run, translated from one trace of all of them.
nue_sm83_guest(sm83_ram_random MAKER make_ram_random.cpp BANKS 0 1 2 3 RAM)
set(NUE_TEST_LINK_ram_random nue_guest_sm83_ram_random)

# Tests that look at the tool's parts.
set(NUE_TEST_LINK_ram_text nue_sm83_recomp_parts)
set(NUE_TEST_LINK_trace_config nue_sm83_recomp_parts)
