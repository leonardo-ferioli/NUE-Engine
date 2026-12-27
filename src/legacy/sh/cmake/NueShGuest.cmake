# A guest program for a test, made by the test itself: a small program (MAKER) assembles it, nue_sh_recomp translates it, and the C++ becomes a library that tests link.
#
#   nue_sh_guest(<name> MAKER <make_x.cpp> [LINK <targets>] [FILES <n>] [FROM <maker's name>])
#
# MAKER is a main() that gets one argument, the folder to write in, and writes <name>.toml there (with  name = "<name>"  and  output = "generated") and the program that it names (Program::save_file,
# tests/legacy/sh/asm/assembler.hpp). LINK is what MAKER and the generated code need: the console's bridge, its loader. The result is the static library nue_guest_<name>, whose users see <name>.h and the macro
# NUE_GUEST_DIR_<name> with the folder, to load the program at run time. FILES: as `files` in the configuration, times the sections that have code.
# One maker can write several guests in its folder: the first has MAKER, the others FROM <the first's name>.
include_guard(GLOBAL)

function(nue_sh_guest name)
    cmake_parse_arguments(G "" "MAKER;FILES;FROM" "LINK" ${ARGN})
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    if(G_FROM)
        set(maker_name "${G_FROM}")
    else()
        set(maker_name "${name}")
    endif()
    set(out "${CMAKE_CURRENT_BINARY_DIR}/guest_${maker_name}")
    file(MAKE_DIRECTORY "${out}/generated")

    if(G_MAKER)
        get_filename_component(maker "${G_MAKER}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
        add_executable(nue_make_${name} "${maker}")
        target_link_libraries(nue_make_${name} PRIVATE nue_legacy_sh nue_sh_isa ${G_LINK})
        target_include_directories(nue_make_${name} PRIVATE "${repository}/tests" "${repository}/tests/legacy")
        nue_legacy_compile_options(nue_make_${name})
        add_custom_command(OUTPUT "${out}/made.stamp"
            COMMAND nue_make_${name} "${out}"
            COMMAND ${CMAKE_COMMAND} -E touch "${out}/made.stamp"
            DEPENDS nue_make_${name}
            COMMENT "sh: assembling the test guest ${name}" VERBATIM)
        add_custom_target(nue_made_${name} DEPENDS "${out}/made.stamp")
    endif()

    set(generated "${out}/generated/${name}.module.cpp")
    math(EXPR last "${G_FILES} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${out}/generated/${name}.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${generated} "${out}/generated/${name}.h"
        COMMAND nue_sh_recomp "${out}/${name}.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} "${out}/generated/${name}.h"
        DEPENDS "${out}/made.stamp" nue_made_${maker_name} nue_sh_recomp
        COMMENT "sh: recompiling the test guest ${name}" VERBATIM)
    add_library(nue_guest_${name} STATIC ${generated} "${out}/generated/${name}.h")
    target_include_directories(nue_guest_${name} PUBLIC "${out}/generated")
    target_link_libraries(nue_guest_${name} PUBLIC nue_legacy_sh ${G_LINK})
    target_compile_definitions(nue_guest_${name} PUBLIC "NUE_GUEST_DIR_${name}=\"${out}\"")
    nue_sh_generated_options(nue_guest_${name})
    set_property(GLOBAL APPEND PROPERTY NUE_LEGACY_TARGETS nue_guest_${name})
endfunction()

# How generated code is compiled, in a port too: results are rounded as the guest's processor is told to (the compiler must not compute them ahead of time in the usual mode), and a product and a sum stay two
# operations unless the code asks for one (fmac).
function(nue_sh_generated_options target)
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE -fno-strict-aliasing -frounding-math -ffp-contract=off -w)
    endif()
endfunction()
