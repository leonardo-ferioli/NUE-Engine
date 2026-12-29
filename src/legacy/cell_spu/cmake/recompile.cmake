# Recompiled SPU programs in a build. Needs nue_spu_recomp, so nothing here does anything where that is not built (Android, iOS).

# Warnings about code that a machine writes: a label nobody jumps to, a register nobody reads.
set_property(GLOBAL PROPERTY NUE_SPU_GENERATED_OPTIONS "-Wno-unused-label;-Wno-unused-variable;-Wno-unused-but-set-variable;-Wno-parentheses-equality;-Wno-unused-value;-Wno-self-assign-overloaded")

# What the recompiler writes for a program: <variable> gets the sources, <variable>_HEADER the header.
function(nue_spu_outputs variable code name files)
    set(all "${code}/${name}.image.cpp")
    math(EXPR last "${files} - 1")
    foreach(n RANGE ${last})
        list(APPEND all "${code}/${name}.${n}.cpp")
    endforeach()
    set(${variable} "${all}" PARENT_SCOPE)
    set(${variable}_HEADER "${code}/${name}.h" PARENT_SCOPE)
endfunction()

# A test that runs recompiled SPU code, with a program that the test itself makes:
#
#   nue_spu_guest_test(<name> GUEST make_guest.cpp TEST guest_test.cpp [CONFIG <file.toml>] [PROGRAMS <program>...] [FILE <file>] [FILES <n>] [LINK <libraries>] [CASES <case>...])
#
# GUEST is a program that gets a folder and writes guest.elf there, or what FILE says: a program file, or a raw image, whose address CONFIG gives then. It is recompiled with the keys
# of CONFIG (recomp/README.md, without file, out, name and files; [[table]] may follow them). TEST is compiled with the result (#include "guest.h": guest_image) and called with that
# folder and, when there are CASES, with the case: one ctest each, <name>_<case>. It returns 0, or 77 for a skipped one.
#
# Several programs: PROGRAMS names them, GUEST writes <program>.elf for each, and TEST includes "<program>.h". When <program>.toml lies next to GUEST, its keys are added.
function(nue_spu_guest_test name)
    cmake_parse_arguments(G "" "GUEST;CONFIG;FILE;FILES" "TEST;LINK;CASES;PROGRAMS" ${ARGN})
    if(NOT TARGET nue_spu_recomp)
        return()
    endif()
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    set(programs ${G_PROGRAMS})
    if(NOT programs)
        set(programs guest)
    endif()
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    set(code "${folder}/code")
    file(MAKE_DIRECTORY "${code}")
    set(own "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    set(includes "${NUE_PPC_SOURCE_ROOT}/tests" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/cell_spu" "${own}")

    add_executable(${name}_make "${G_GUEST}")
    nue_ppc_options(${name}_make)
    target_include_directories(${name}_make PRIVATE ${includes})
    target_link_libraries(${name}_make PRIVATE nue_spu_tools ${G_LINK})

    set(options "")
    if(G_CONFIG)
        file(READ "${G_CONFIG}" options)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${G_CONFIG}")
    endif()
    get_filename_component(beside "${G_GUEST}" DIRECTORY)
    set(generated "")
    set(headers "")
    set(configurations "")
    set(recompile "")
    foreach(program IN LISTS programs)
        set(file "${program}.elf")
        if(G_FILE)
            set(file "${G_FILE}")
        endif()
        set(more "")
        if(G_PROGRAMS AND EXISTS "${beside}/${program}.toml")
            file(READ "${beside}/${program}.toml" more)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${beside}/${program}.toml")
        endif()
        set(configuration "${folder}/${program}.recomp.toml")
        file(CONFIGURE OUTPUT "${configuration}" CONTENT "[main]\nfile = \"${file}\"\nout = \"code\"\nname = \"${program}\"\nfiles = ${G_FILES}\n${options}\n${more}" @ONLY)
        list(APPEND configurations "${configuration}")
        list(APPEND recompile COMMAND nue_spu_recomp "${configuration}")
        nue_spu_outputs(made "${code}" ${program} ${G_FILES})
        list(APPEND generated ${made})
        list(APPEND headers "${made_HEADER}")
    endforeach()
    add_custom_command(OUTPUT ${generated} ${headers}
        COMMAND ${name}_make "${folder}"
        ${recompile}
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} ${headers}      # the recompiler leaves unchanged files alone
        DEPENDS ${name}_make nue_spu_recomp ${configurations}
        COMMENT "${name}: recompiling its guest" VERBATIM)

    add_executable(${name} ${G_TEST} ${generated} ${headers})
    nue_ppc_options(${name})
    target_include_directories(${name} PRIVATE "${code}" ${includes})
    target_link_libraries(${name} PRIVATE nue_legacy_cell_spu ${G_LINK})
    get_property(quiet GLOBAL PROPERTY NUE_SPU_GENERATED_OPTIONS)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "${quiet}")
    if(NOT G_CASES)
        add_test(NAME ${name} COMMAND ${name} "${folder}")
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
    foreach(case IN LISTS G_CASES)
        add_test(NAME ${name}_${case} COMMAND ${name} "${folder}" ${case})
        set_tests_properties(${name}_${case} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
endfunction()

# An SPU program next to a PPU one, in a test of another module: <target> is a test that nue_ppc_guest_test() or nue_spu_guest_test() has declared in the same CMakeLists.txt, and its
# GUEST writes <name>.elf too.
#
#   nue_spu_translate(<target> <folder> <name> [CONFIG <file.toml>] [FILES <n>])
#
# <folder> is the one that GUEST gets: ${CMAKE_CURRENT_BINARY_DIR}/<target>.guest, or just <target>.guest. The code goes into <folder>/spu and is compiled into <target>, whose sources
# can include "<name>.h" then: <name>_image.
function(nue_spu_translate target folder name)
    cmake_parse_arguments(T "" "CONFIG;FILES" "" ${ARGN})
    if(NOT TARGET nue_spu_recomp OR NOT TARGET ${target})
        return()
    endif()
    if(NOT T_FILES)
        set(T_FILES 1)
    endif()
    get_filename_component(folder "${folder}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    set(options "")
    if(T_CONFIG)
        file(READ "${T_CONFIG}" options)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${T_CONFIG}")
    endif()
    set(code "${folder}/spu")
    file(MAKE_DIRECTORY "${code}")
    set(configuration "${folder}/${name}.spu.toml")
    file(CONFIGURE OUTPUT "${configuration}" CONTENT "[main]\nfile = \"${name}.elf\"\nout = \"spu\"\nname = \"${name}\"\nfiles = ${T_FILES}\n${options}" @ONLY)
    # The program is there once the target's own guest has been made, and that is so when its code has been written.
    get_target_property(sources ${target} SOURCES)
    set(after "")
    foreach(source IN LISTS sources)
        string(FIND "${source}" "${folder}/code/" at)
        if(at EQUAL 0)
            list(APPEND after "${source}")
        endif()
    endforeach()
    if(NOT after)
        message(FATAL_ERROR "nue_spu_translate(${target}): nothing in ${folder}/code belongs to it. Is that the folder of its guest?")
    endif()
    nue_spu_outputs(generated "${code}" ${name} ${T_FILES})
    add_custom_command(OUTPUT ${generated} "${generated_HEADER}"
        COMMAND nue_spu_recomp "${configuration}"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} "${generated_HEADER}"
        DEPENDS nue_spu_recomp "${configuration}" ${after}
        COMMENT "${target}: recompiling its SPU program ${name}" VERBATIM)
    target_sources(${target} PRIVATE ${generated} "${generated_HEADER}")
    target_include_directories(${target} PRIVATE "${code}")
    target_link_libraries(${target} PRIVATE nue_legacy_cell_spu)
    get_property(quiet GLOBAL PROPERTY NUE_SPU_GENERATED_OPTIONS)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "${quiet}")
endfunction()
