# Cartridges for a test, made by the test itself: a small program (MAKER) assembles them, nue_sm83_recomp translates them, and the C++ becomes a library that tests link.
#
#   nue_sm83_guest(<name> MAKER <make_x.cpp> BANKS <n ...> [RAM] [LINK <targets>] [FROM <maker's name>] [TOOL <target>])
#
# MAKER is a main() that gets one argument, the folder to write in, and writes <name>.toml there (with  name = "<name>"  and  output = "generated") and the ROM that it names (tests/legacy/sm83/asm/assembler.hpp).
# BANKS: the banks in which the tool finds code, one file for each (<name>.bank_NNN.cpp, three decimal digits). RAM says that the program is about code in memory; its file (<name>.ram.cpp) is always built, since the
# tool finds the routine that starts a transfer to object memory in any ROM by itself. The result is the static library nue_guest_<name>, whose users see <name>.h and the macro NUE_GUEST_DIR_<name> with the folder, to
# load the ROM at run time.
# One maker can write many cartridges in its folder: the first has MAKER, the others FROM <the first's name>.
# TOOL: another program than nue_sm83_recomp that takes the same file and writes the same output.
include_guard(GLOBAL)

function(nue_sm83_guest name)
    cmake_parse_arguments(G "RAM" "MAKER;FROM;TOOL" "LINK;BANKS" ${ARGN})
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    if(G_FROM)
        set(maker_name "${G_FROM}")
    else()
        set(maker_name "${name}")
    endif()
    if(NOT G_TOOL)
        set(G_TOOL nue_sm83_recomp)
    endif()
    set(out "${CMAKE_CURRENT_BINARY_DIR}/guest_${maker_name}")
    file(MAKE_DIRECTORY "${out}/generated")

    if(G_MAKER)
        get_filename_component(maker "${G_MAKER}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
        add_executable(nue_make_${name} "${maker}")
        target_link_libraries(nue_make_${name} PRIVATE nue_legacy_sm83 nue_sm83_isa ${G_LINK})
        target_include_directories(nue_make_${name} PRIVATE "${repository}/tests" "${repository}/tests/legacy" "${repository}/tests/legacy/sm83")
        nue_legacy_compile_options(nue_make_${name})
        add_custom_command(OUTPUT "${out}/made.stamp"
            COMMAND nue_make_${name} "${out}"
            COMMAND ${CMAKE_COMMAND} -E touch "${out}/made.stamp"
            DEPENDS nue_make_${name}
            COMMENT "sm83: assembling the test guest ${name}" VERBATIM)
        add_custom_target(nue_made_${name} DEPENDS "${out}/made.stamp")
    endif()

    set(generated "${out}/generated/${name}.program.cpp")
    foreach(bank IN LISTS G_BANKS)
        set(digits "00${bank}")
        string(LENGTH "${digits}" length)
        math(EXPR from "${length} - 3")
        string(SUBSTRING "${digits}" ${from} 3 digits)
        list(APPEND generated "${out}/generated/${name}.bank_${digits}.cpp")
    endforeach()
    list(APPEND generated "${out}/generated/${name}.ram.cpp")
    add_custom_command(OUTPUT ${generated} "${out}/generated/${name}.h"
        COMMAND ${G_TOOL} "${out}/${name}.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} "${out}/generated/${name}.h"
        DEPENDS "${out}/made.stamp" nue_made_${maker_name} ${G_TOOL}
        COMMENT "sm83: recompiling the test guest ${name}" VERBATIM)
    add_library(nue_guest_${name} STATIC ${generated} "${out}/generated/${name}.h")
    target_include_directories(nue_guest_${name} PUBLIC "${out}/generated")
    target_link_libraries(nue_guest_${name} PUBLIC nue_legacy_sm83 ${G_LINK})
    target_compile_definitions(nue_guest_${name} PUBLIC "NUE_GUEST_DIR_${name}=\"${out}\"")
    if(NOT MSVC)
        target_compile_options(nue_guest_${name} PRIVATE -w)
    endif()
    set_property(GLOBAL APPEND PROPERTY NUE_LEGACY_TARGETS nue_guest_${name})
endfunction()
