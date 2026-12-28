# Programs of the vector units for a test, made by the test itself: a small program (MAKER) writes them, nue_ps2_vu_recomp translates them, and the C++ becomes a library that tests link. The vector unit's
# NueMipsGuest.cmake.
#
#   nue_vu_guest(<name> MAKER <make_x.cpp> [LINK <targets>] [FILES <n>] [OPTIMISE <flag>])
#
# MAKER is a main() that gets one argument, the folder to write in, and writes <name>.toml there (with  name = "<name>",  output = "generated"  and  files = <n>) and the programs that it names (write_program). LINK is
# what MAKER needs besides nue_legacy_ps2_vu_recomp. The result is the static library nue_vu_guest_<name>, whose users see <name>.h with <name>_programs, and the macro NUE_VU_GUEST_DIR_<name> with the folder.
# OPTIMISE, -O1 for example, is for guests of thousands of programs, whose speed does not matter.
include_guard(GLOBAL)

function(nue_vu_guest name)
    cmake_parse_arguments(G "" "MAKER;FILES;OPTIMISE" "LINK" ${ARGN})
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    set(out "${CMAKE_CURRENT_BINARY_DIR}/vu_guest_${name}")
    file(MAKE_DIRECTORY "${out}/generated")

    get_filename_component(maker "${G_MAKER}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
    add_executable(nue_make_vu_${name} "${maker}")
    target_link_libraries(nue_make_vu_${name} PRIVATE nue_legacy_ps2_vu_recomp ${G_LINK})
    target_include_directories(nue_make_vu_${name} PRIVATE "${repository}/tests" "${repository}/tests/legacy")
    nue_legacy_compile_options(nue_make_vu_${name})

    set(generated "${out}/generated/${name}.cpp")
    if(G_FILES GREATER 1)
        math(EXPR last "${G_FILES} - 1")
        foreach(n RANGE ${last})
            list(APPEND generated "${out}/generated/${name}.${n}.cpp")
        endforeach()
    endif()
    add_custom_command(OUTPUT ${generated} "${out}/generated/${name}.h"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${out}/programs"
        COMMAND nue_make_vu_${name} "${out}"
        COMMAND nue_ps2_vu_recomp "${out}/${name}.toml"
        DEPENDS nue_make_vu_${name} nue_ps2_vu_recomp
        COMMENT "ps2 vu: translating the test programs ${name}" VERBATIM)
    add_library(nue_vu_guest_${name} STATIC ${generated} "${out}/generated/${name}.h")
    target_include_directories(nue_vu_guest_${name} PUBLIC "${out}/generated")
    target_link_libraries(nue_vu_guest_${name} PUBLIC nue_legacy_ps2_vu_recomp)
    target_compile_definitions(nue_vu_guest_${name} PUBLIC "NUE_VU_GUEST_DIR_${name}=\"${out}\"")
    if(NOT MSVC)
        target_compile_options(nue_vu_guest_${name} PRIVATE -fno-strict-aliasing -w ${G_OPTIMISE})
    endif()
    set_property(GLOBAL APPEND PROPERTY NUE_LEGACY_TARGETS nue_vu_guest_${name})
endfunction()
