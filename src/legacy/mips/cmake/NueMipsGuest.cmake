# A guest program for a test, made by the test itself: a small program (MAKER) assembles it, nue_mips_recomp translates it, and the C++ becomes a library that tests link.
#
#   nue_mips_guest(<name> MAKER <make_x.cpp> [LINK <targets>] [FILES <n>])
#
# MAKER is a main() that gets one argument, the folder to write in, and writes <name>.toml there (with  name = "<name>"  and  output = "generated") and the program that it names
# (Program::save_file, tests/legacy/mips/asm/assembler.hpp). LINK is what MAKER and the generated code need: the console's bridge, its loader. The result is the static library
# nue_guest_<name>, whose users see <name>.h and the macro NUE_GUEST_DIR_<name> with the folder, to load the program at run time.
include_guard(GLOBAL)

function(nue_mips_guest name)
    cmake_parse_arguments(G "" "MAKER;FILES" "LINK" ${ARGN})
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    set(out "${CMAKE_CURRENT_BINARY_DIR}/guest_${name}")
    file(MAKE_DIRECTORY "${out}/generated")

    get_filename_component(maker "${G_MAKER}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
    add_executable(nue_make_${name} "${maker}")
    target_link_libraries(nue_make_${name} PRIVATE nue_legacy_mips ${G_LINK})
    target_include_directories(nue_make_${name} PRIVATE "${repository}/tests" "${repository}/tests/legacy")
    nue_legacy_compile_options(nue_make_${name})

    set(generated "${out}/generated/${name}.module.cpp")
    math(EXPR last "${G_FILES} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${out}/generated/${name}.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${generated} "${out}/generated/${name}.h"
        COMMAND nue_make_${name} "${out}"
        COMMAND nue_mips_recomp "${out}/${name}.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} "${out}/generated/${name}.h"
        DEPENDS nue_make_${name} nue_mips_recomp
        COMMENT "mips: recompiling the test guest ${name}" VERBATIM)
    add_library(nue_guest_${name} STATIC ${generated} "${out}/generated/${name}.h")
    target_include_directories(nue_guest_${name} PUBLIC "${out}/generated")
    target_link_libraries(nue_guest_${name} PUBLIC nue_legacy_mips ${G_LINK})
    target_compile_definitions(nue_guest_${name} PUBLIC "NUE_GUEST_DIR_${name}=\"${out}\"")
    if(NOT MSVC)
        target_compile_options(nue_guest_${name} PRIVATE -fno-strict-aliasing -w)
    endif()
    set_property(GLOBAL APPEND PROPERTY NUE_LEGACY_TARGETS nue_guest_${name})
endfunction()
