# Whole titles: an XBE that the test writes, unpacked by nue_xbox_unpack, recompiled by nue_x86_recomp, compiled, and run on the bridge and the kernel, with whichever
# chips are part of the build. One folder per title, each with a guest.cmake that calls nue_x86_guest_test(... UNPACK ...).
file(GLOB titles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*/guest.cmake")
foreach(title IN LISTS titles)
    get_filename_component(NUE_X86_GUEST_FOLDER "${title}" DIRECTORY)
    include("${title}")
endforeach()
