# Suites that other projects made, read from a checkout and never copied. They are built when the folder of one is given, as .github/workflows/legacy-x86-suites.yml does:
#   NUE_X86_FEX_DIR      unittests/32Bit_ASM of FEX (MIT): programs in assembly with the registers they end with. Needs nasm
#   NUE_X86_80386_DIR    v1_ex_real_mode of SingleStepTests/80386 (public domain), its files unpacked (*.MOO): single instructions, recorded from an Intel 386EX
set(NUE_X86_FEX_DIR "" CACHE PATH "legacy_x86: unittests/32Bit_ASM of a checkout of FEX")
set(NUE_X86_80386_DIR "" CACHE PATH "legacy_x86: the unpacked files of SingleStepTests/80386")
set(NUE_X86_80386_TESTS 24 CACHE STRING "legacy_x86: how many tests of each file of SingleStepTests/80386 are recompiled")
set(suites "${CMAKE_CURRENT_LIST_DIR}")
set(suite_files 16)

# nue_x86_suite(<name> SOURCES <of the program that writes the cases>... ARGUMENTS <...> DEPENDS <...>): <name>_make writes <name>.<n>.cpp, which are compiled with <name>_run.cpp
function(nue_x86_suite name)
    cmake_parse_arguments(S "" "" "SOURCES;ARGUMENTS;DEPENDS" ${ARGN})
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/suites/${name}")
    add_executable(nue_x86_suite_${name}_make "${suites}/${name}_make.cpp" ${S_SOURCES})
    nue_x86_options(nue_x86_suite_${name}_make)
    target_include_directories(nue_x86_suite_${name}_make PRIVATE "${suites}/.." "${NUE_X86_SOURCE_ROOT}/tests")
    target_link_libraries(nue_x86_suite_${name}_make PRIVATE nue_x86_tools)
    set(generated "${folder}/${name}.tests.cpp")
    math(EXPR last "${suite_files} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${folder}/${name}.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${generated}
        COMMAND nue_x86_suite_${name}_make "${folder}" ${suite_files} ${S_ARGUMENTS}
        COMMAND ${CMAKE_COMMAND} -E touch ${generated}
        DEPENDS nue_x86_suite_${name}_make ${S_DEPENDS} COMMENT "nue_test_legacy_x86_suite_${name}: through the recompiler" VERBATIM)
    add_executable(nue_test_legacy_x86_suite_${name} "${suites}/${name}_run.cpp" ${generated})
    nue_x86_options(nue_test_legacy_x86_suite_${name})
    target_include_directories(nue_test_legacy_x86_suite_${name} PRIVATE "${suites}" "${suites}/..")
    target_link_libraries(nue_test_legacy_x86_suite_${name} PRIVATE nue_legacy_x86)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-Wno-unused;-Wno-unused-value;-Wno-parentheses-equality;-Wno-self-assign;-Wno-tautological-compare")
    add_test(NAME nue_test_legacy_x86_suite_${name} COMMAND nue_test_legacy_x86_suite_${name} "${folder}")
    set_tests_properties(nue_test_legacy_x86_suite_${name} PROPERTIES TIMEOUT 300)
endfunction()

if(NUE_X86_FEX_DIR)
    find_program(NUE_X86_NASM NAMES nasm REQUIRED NO_CMAKE_FIND_ROOT_PATH)
    file(GLOB_RECURSE sources RELATIVE "${NUE_X86_FEX_DIR}" "${NUE_X86_FEX_DIR}/*.asm")
    list(FILTER sources EXCLUDE REGEX "^VEX/")                                  # AVX
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/suites/fex")
    set(list "")
    set(binaries "")
    set(index 0)
    foreach(source IN LISTS sources)
        get_filename_component(own "${NUE_X86_FEX_DIR}/${source}" DIRECTORY)
        # As FEX assembles them, but without the segment registers, which are as they should be.
        file(CONFIGURE OUTPUT "${folder}/asm/${index}.asm" CONTENT "BITS 32\norg 10000h\n%include \"${NUE_X86_FEX_DIR}/${source}\"\n" @ONLY)
        add_custom_command(OUTPUT "${folder}/asm/${index}.bin" COMMAND "${NUE_X86_NASM}" -w-all -f bin -i "${own}/" "${folder}/asm/${index}.asm" -o "${folder}/asm/${index}.bin"
            DEPENDS "${NUE_X86_FEX_DIR}/${source}" COMMENT "nasm ${source}" VERBATIM)
        string(APPEND list "${index} ${source}\n")
        list(APPEND binaries "${folder}/asm/${index}.bin")
        math(EXPR index "${index} + 1")
    endforeach()
    file(CONFIGURE OUTPUT "${folder}/list.txt" CONTENT "${list}" @ONLY)
    nue_x86_suite(fex ARGUMENTS "${NUE_X86_FEX_DIR}" DEPENDS ${binaries} "${folder}/list.txt")
endif()

if(NUE_X86_80386_DIR)
    nue_x86_suite(moo SOURCES "${suites}/../describe.cpp" ARGUMENTS "${NUE_X86_80386_DIR}" ${NUE_X86_80386_TESTS})
endif()
