# Programs in C, compiled by clang and lld-link for i686 Windows with the instructions of a Pentium III, on any host; read by a small PE reader; recompiled; and compared
# with what the same source prints when it is compiled for the host.
#   nue_test_legacy_x86_c_<kind>_<program>      kind: sse    -O2, float in SSE, double in x87
#                                                     x87    -Os, both in x87
#                                                     plain  -O0: every variable in memory, a frame in every function
#   nue_test_legacy_x86_c_<kind>_functions      what the analysis found against the linker's map
set(c "${NUE_X86_GUEST_FOLDER}")
find_program(NUE_X86_LLD_LINK NAMES lld-link NO_CMAKE_FIND_ROOT_PATH)
if(NOT NUE_X86_LLD_LINK)
    message(STATUS "legacy_x86: lld-link not found, the tests with programs in C are left out")
    return()
endif()
add_executable(nue_x86_c_unpack "${c}/unpack.cpp")
nue_x86_options(nue_x86_c_unpack)
target_link_libraries(nue_x86_c_unpack PRIVATE nue_legacy_x86)

set(c_shared output checksums sorting wide_numbers matrices strings function_pointers switches conversions)
set(c_programs checksums sorting wide_numbers matrices strings function_pointers switches conversions exceptions)
set(c_flags_sse -O2)
set(c_flags_x87 -Os -mno-sse -DNO_SSE)
set(c_flags_plain -O0 -mno-sse -DNO_SSE)
file(GLOB c_headers CONFIGURE_DEPENDS "${c}/programs/*.h")

foreach(kind sse x87 plain)
    set(name nue_test_legacy_x86_c_${kind})
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/c/${kind}")
    file(MAKE_DIRECTORY "${folder}")
    set(objects "")
    set(object_rules "")
    foreach(source ${c_shared} exceptions seh apart support entry)
        add_custom_command(OUTPUT "${folder}/${source}.obj"
            COMMAND "${CMAKE_C_COMPILER}" --target=i686-pc-windows-msvc -march=pentium3 -mno-sse2 -std=gnu11 ${c_flags_${kind}} -DGUEST -ffreestanding -fms-extensions -fno-stack-protector -mno-stack-arg-probe
                -fno-math-errno -ffp-contract=off -Wall -Wextra -Wno-unused-function -c "${c}/programs/${source}.c" -o "${folder}/${source}.obj"
            DEPENDS "${c}/programs/${source}.c" ${c_headers} COMMENT "${name}: ${source}.c for the guest" VERBATIM)
        list(APPEND objects "${folder}/${source}.obj")
    endforeach()
    add_custom_command(OUTPUT "${folder}/guest.exe" "${folder}/guest.map"
        COMMAND "${NUE_X86_LLD_LINK}" /nologo /machine:x86 /nodefaultlib /fixed /base:0x10000 /safeseh:no /subsystem:console /entry:entry "/map:${folder}/guest.map" "/out:${folder}/guest.exe" ${objects}
        DEPENDS ${objects} COMMENT "${name}: linking its guest" VERBATIM)
    set(generated "${folder}/code/guest.0.cpp" "${folder}/code/guest.1.cpp" "${folder}/code/guest.2.cpp" "${folder}/code/guest.3.cpp" "${folder}/code/guest.module.cpp")
    file(CONFIGURE OUTPUT "${folder}/recomp.toml" CONTENT "[main]\nprogram = \"program\"\nout = \"code\"\nfiles = 4\ncomments = true\nreport = \"found.toml\"\n\n[memory]\nhigh = 0xF0000000\n" @ONLY)
    add_custom_command(OUTPUT ${generated}
        COMMAND nue_x86_c_unpack "${folder}/guest.exe" "${folder}/program"
        COMMAND nue_x86_recomp "${folder}/recomp.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated}
        DEPENDS nue_x86_c_unpack nue_x86_recomp "${folder}/guest.exe" "${folder}/recomp.toml" COMMENT "${name}: recompiling its guest" VERBATIM)
    # The same source for the host. Its floats are floats: nothing keeps more bits than the type has.
    set(host "")
    foreach(source IN LISTS c_shared)
        list(APPEND host "${c}/programs/${source}.c")
    endforeach()
    add_library(nue_x86_c_host_${kind} OBJECT ${host})
    target_compile_options(nue_x86_c_host_${kind} PRIVATE -std=gnu11 -O2 -ffp-contract=off -fno-math-errno -Wall -Wextra -Wno-unused-function)
    if(NOT kind STREQUAL "sse")
        target_compile_definitions(nue_x86_c_host_${kind} PRIVATE NO_SSE)
    endif()
    add_executable(${name} "${c}/run.cpp" ${generated} $<TARGET_OBJECTS:nue_x86_c_host_${kind}>)
    nue_x86_options(${name})
    target_include_directories(${name} PRIVATE "${NUE_X86_SOURCE_ROOT}/tests")
    target_link_libraries(${name} PRIVATE nue_legacy_x86)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-Wno-unused;-Wno-unused-value;-Wno-parentheses-equality;-Wno-self-assign;-Wno-tautological-compare")
    foreach(program IN LISTS c_programs ITEMS functions)
        add_test(NAME ${name}_${program} COMMAND ${name} "${folder}" ${program})
        set_tests_properties(${name}_${program} PROPERTIES TIMEOUT 120)
    endforeach()
endforeach()
