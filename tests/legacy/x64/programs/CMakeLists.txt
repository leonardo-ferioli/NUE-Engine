# Programs as a compiler makes them, through the whole recompiler: the C and C++ of this folder compiled for this machine, whose answers are the expected ones,
# and for each dialect at two levels of optimisation, linked, recompiled, compiled again and run.
#   win64_*   Windows on x86-64, a PE made by lld-link: the dialect of Xbox One. _jaguar: with everything its processor has, AVX included
#   ps4_*     PlayStation 4, linked by ld.lld with ps4.ld, given the console's dynamic tables by make_title.cpp and the image writer of the loader's tests
# Tests: nue_test_legacy_x64_programs_<variant>_<part>. No SDK: what a guest needs of the C and C++ libraries is support.c, unwinder.cpp and cxx_runtime.cpp.
set(_missing "")
if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    set(_missing "a clang as the C compiler of this build (vectors, __int128)")
endif()
find_program(NUE_X64_CLANG NAMES clang clang-20 clang-19 clang-18 NO_CMAKE_FIND_ROOT_PATH)
find_program(NUE_X64_LLD_LINK NAMES lld-link lld-link-20 lld-link-19 lld-link-18 NO_CMAKE_FIND_ROOT_PATH)
find_program(NUE_X64_LD_LLD NAMES ld.lld ld.lld-20 ld.lld-19 ld.lld-18 NO_CMAKE_FIND_ROOT_PATH)
foreach(_tool NUE_X64_CLANG NUE_X64_LLD_LINK NUE_X64_LD_LLD)
    if(NOT ${_tool})
        list(APPEND _missing "${_tool}")
    endif()
endforeach()
if(_missing)
    if(DEFINED ENV{CI})
        message(FATAL_ERROR "legacy_x64: the programs of tests/legacy/x64/programs cannot be made, and here they have to be. Not found: ${_missing}")
    endif()
    message(STATUS "legacy_x64: the programs of tests/legacy/x64/programs are left out. Not found: ${_missing}")
    return()
endif()

set(_source "${CMAKE_CURRENT_LIST_DIR}")
set(_out "${CMAKE_CURRENT_BINARY_DIR}/made")
file(MAKE_DIRECTORY "${_out}")

# ---- the compilers of the two consoles
set(_common -DGUEST=1 -nostdinc -ffp-contract=off -fno-math-errno -fno-strict-aliasing -fasynchronous-unwind-tables -Wno-everything -c)
set(_win64 "${NUE_X64_CLANG}" --target=x86_64-pc-windows-msvc ${_common})
# Clang knows the console's dialect without its SDK, if it was built with it. If not, the ordinary System V one for the same processor.
file(WRITE "${_out}/try.c" "int answer(int x) { return x + 1; }\n")
execute_process(COMMAND "${NUE_X64_CLANG}" --target=x86_64-scei-ps4 -nostdinc -Wno-everything -c "${_out}/try.c" -o "${_out}/try.o"
                RESULT_VARIABLE _failed OUTPUT_QUIET ERROR_QUIET)
if(_failed)
    set(_ps4_target --target=x86_64-unknown-freebsd -march=btver2)
else()
    set(_ps4_target --target=x86_64-scei-ps4 -fdeclspec)
endif()
message(STATUS "legacy_x64: the PlayStation 4 programs are compiled with ${_ps4_target}")
set(_ps4 "${NUE_X64_CLANG}" ${_ps4_target} -fPIC -fvisibility=hidden ${_common})
set(_cxx -std=c++17 -fexceptions -fcxx-exceptions -frtti -fno-threadsafe-statics)

add_executable(nue_x64_make_title make_title.cpp)
target_include_directories(nue_x64_make_title PRIVATE "${NUE_X64_ROOT}/tests/legacy" "${NUE_X64_ROOT}/include")
target_compile_features(nue_x64_make_title PRIVATE cxx_std_20)
if(WIN32)
    target_compile_definitions(nue_x64_make_title PRIVATE NOMINMAX)
endif()

# ---- what this machine makes of them
set(_native_sources compute.c compute_floats.c jumps.c cxx.cpp long_double.c)
set_source_files_properties(${_native_sources} PROPERTIES COMPILE_OPTIONS "-O2;-ffp-contract=off;-fno-math-errno;-w")
add_library(nue_x64_programs_native STATIC ${_native_sources})

set(_headers "${_source}/guest.h" "${_source}/compute.h" "${_source}/unwinder.hpp")
set(_in_all compute.c compute_floats.c long_double.c jumps.c cxx.cpp)
# nue_x64_programs(<variant> <win64 or ps4> <what the test calls it> <options of the compiler>...)
function(nue_x64_programs variant dialect title)
    set(_dir "${_out}/${variant}")
    file(MAKE_DIRECTORY "${_dir}/code")
    set(_objects)
    set(_sources ${_in_all})
    if(dialect STREQUAL "ps4")
        list(APPEND _sources unwinder.cpp cxx_runtime.cpp)
    endif()
    foreach(_file IN LISTS _sources ITEMS support.c)
        set(_options)
        if(_file MATCHES "\\.cpp$")
            set(_options ${_cxx})
        endif()
        if(_file MATCHES "support|jumps")                                       # the library itself, and a name that the compiler has ideas about
            list(APPEND _options -fno-builtin -ffreestanding)
        endif()
        add_custom_command(OUTPUT "${_dir}/${_file}.o"
            COMMAND ${_${dialect}} ${ARGN} ${_options} "${_source}/${_file}" -o "${_dir}/${_file}.o"
            DEPENDS "${_source}/${_file}" ${_headers} COMMENT "x64: ${_file} for ${variant}" VERBATIM)
        list(APPEND _objects "${_dir}/${_file}.o")
    endforeach()
    if(dialect STREQUAL "win64")
        set(_image "${_dir}/programs.dll")
        add_custom_command(OUTPUT "${_image}"
            COMMAND "${NUE_X64_LLD_LINK}" /lib /nologo /machine:x64 "/def:${_source}/host.def" "/out:${_dir}/host.lib"
            COMMAND "${NUE_X64_LLD_LINK}" /nologo /machine:x64 /nodefaultlib /dynamicbase /dll /noentry "/out:${_image}" ${_objects} "${_dir}/host.lib"
            DEPENDS ${_objects} "${_source}/host.def" COMMENT "x64: linking ${variant}" VERBATIM)
    else()
        set(_image "${_dir}/programs.prx")
        add_custom_command(OUTPUT "${_image}"
            COMMAND "${NUE_X64_LD_LLD}" -shared -Bsymbolic -z now -z norelro -z max-page-size=0x4000 --hash-style=sysv --eh-frame-hdr
                    -T "${_source}/ps4.ld" -o "${_dir}/programs.elf" ${_objects}
            COMMAND nue_x64_make_title "${_dir}/programs.elf" "${_image}" programs
            DEPENDS ${_objects} "${_source}/ps4.ld" nue_x64_make_title COMMENT "x64: linking ${variant}" VERBATIM)
    endif()
    nue_x64_recompile(_plain plain "${_image}" "${_dir}/code" CONFIG "${_source}/programs.toml")
    nue_x64_recompile(_fast fast "${_image}" "${_dir}/code" CONFIG "${_source}/programs.toml" ARGUMENTS --fast)
    set(_test nue_test_legacy_x64_programs_${variant})
    add_executable(${_test} run_program.cpp ${_plain} ${_fast})
    target_include_directories(${_test} PRIVATE "${NUE_X64_ROOT}/tests" "${NUE_X64_ROOT}/tests/legacy/x64" "${_dir}/code")
    target_link_libraries(${_test} PRIVATE nue_x64_programs_native nue_legacy_x64 nue_x64_recomp_core)
    target_compile_definitions(${_test} PRIVATE "NUE_X64_PROGRAMS=\"${title}\"")
    nue_x64_generated_options(${_test})
    if(WIN32)
        target_link_options(${_test} PRIVATE "LINKER:/STACK:8388608")          # a function of the guest is one of the host, and the programs call deep
    endif()
    set(_parts compute jumps cxx)
    if(dialect STREQUAL "ps4")
        list(APPEND _parts long_double)
    endif()
    foreach(_part IN LISTS _parts)
        add_test(NAME ${_test}_${_part} COMMAND ${_test} "${_image}" ${_part})
        set_tests_properties(${_test}_${_part} PROPERTIES TIMEOUT 300)
    endforeach()
endfunction()

nue_x64_programs(win64_O0 win64 "Windows -O0" -O0)
nue_x64_programs(win64_O2 win64 "Windows -O2" -O2)
nue_x64_programs(win64_jaguar win64 "Windows -O2 -march=btver2" -O2 -march=btver2)
nue_x64_programs(ps4_O0 ps4 "PlayStation 4 -O0" -O0)
nue_x64_programs(ps4_O2 ps4 "PlayStation 4 -O2" -O2)

# ---- Xbox One's own programs, which ask for the console
add_subdirectory(xone)
