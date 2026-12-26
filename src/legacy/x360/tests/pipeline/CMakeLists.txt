# End to end without game data: write a tiny PowerPC executable, recompile it with nue_x360_recomp, compile the C++ it writes, and run that code in
# NUE's guest arena. nue_x360_make_guest assembles the guest by hand, so nothing here needs a PowerPC toolchain or a console file.
set(_out "${CMAKE_CURRENT_BINARY_DIR}/guest")
file(MAKE_DIRECTORY "${_out}")
add_executable(nue_x360_make_guest make_guest.cpp)
target_compile_features(nue_x360_make_guest PRIVATE cxx_std_20)

set(_ctx "${NUE_X360_ROOT}/include/nue_legacy/x360/ppc_context.h")
set(_gen "${_out}/ppc/ppc_recomp.0.cpp" "${_out}/ppc/ppc_func_mapping.cpp")
set(_gen_headers "${_out}/ppc/ppc_config.h" "${_out}/ppc/ppc_context.h" "${_out}/ppc/ppc_recomp_shared.h")
add_custom_command(OUTPUT ${_gen} ${_gen_headers} "${_out}/guest.elf"
    COMMAND nue_x360_make_guest "${_out}"
    COMMAND nue_x360_recomp "${_out}/guest.toml" "${_ctx}"
    COMMAND ${CMAKE_COMMAND} -E touch ${_gen} ${_gen_headers}   # the recompiler leaves unchanged files alone
    DEPENDS nue_x360_make_guest nue_x360_recomp "${_ctx}"
    COMMENT "x360: recompiling the test guest" VERBATIM)

add_executable(nue_test_legacy_x360 test_pipeline.cpp ${_gen} ${_gen_headers})
target_include_directories(nue_test_legacy_x360 PRIVATE "${_out}/ppc")
target_link_libraries(nue_test_legacy_x360 PRIVATE nue::legacy_x360)
target_compile_options(nue_test_legacy_x360 PRIVATE -fno-strict-aliasing)
set_source_files_properties(${_gen} PROPERTIES COMPILE_OPTIONS "-w")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|x64")
    target_compile_options(nue_test_legacy_x360 PRIVATE -msse4.1)
endif()
foreach(_case scalar calls vector unaligned shifts half_float rounding layout)
    add_test(NAME nue_test_legacy_x360_${_case} COMMAND nue_test_legacy_x360 "${_out}/guest.elf" ${_case})
endforeach()

# The same guest translated with registers in locals (non_volatile_as_local, volatile_as_local, direct_calls).
set(_fast "${_out}/ppc_fast/ppc_recomp.0.cpp" "${_out}/ppc_fast/ppc_func_mapping.cpp")
set(_fast_headers "${_out}/ppc_fast/ppc_config.h" "${_out}/ppc_fast/ppc_context.h" "${_out}/ppc_fast/ppc_recomp_shared.h")
add_custom_command(OUTPUT ${_fast} ${_fast_headers}
    COMMAND nue_x360_recomp "${_out}/fast.toml" "${_ctx}"
    COMMAND ${CMAKE_COMMAND} -E touch ${_fast} ${_fast_headers}
    DEPENDS "${_out}/guest.elf" nue_x360_recomp "${_ctx}"
    COMMENT "x360: recompiling the test guest with registers in locals" VERBATIM)
add_executable(nue_test_legacy_x360_fast test_pipeline.cpp ${_fast} ${_fast_headers})
target_include_directories(nue_test_legacy_x360_fast PRIVATE "${_out}/ppc_fast")
target_link_libraries(nue_test_legacy_x360_fast PRIVATE nue::legacy_x360)
target_compile_options(nue_test_legacy_x360_fast PRIVATE -fno-strict-aliasing)
set_source_files_properties(${_fast} PROPERTIES COMPILE_OPTIONS "-w")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|x64")
    target_compile_options(nue_test_legacy_x360_fast PRIVATE -msse4.1)
endif()
foreach(_case scalar calls vector unaligned shifts)
    add_test(NAME nue_test_legacy_x360_fast_${_case} COMMAND nue_test_legacy_x360_fast "${_out}/guest.elf" ${_case})
endforeach()

# The recompiler must refuse, with exit code != 0, what it cannot translate faithfully or cannot read.
add_test(NAME nue_test_legacy_x360_bad_code COMMAND nue_x360_recomp "${_out}/bad.toml" "${_ctx}")
add_test(NAME nue_test_legacy_x360_missing_file COMMAND nue_x360_recomp "${_out}/missing.toml" "${_ctx}")
set_tests_properties(nue_test_legacy_x360_bad_code PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: failing because of the problems above")
set_tests_properties(nue_test_legacy_x360_missing_file PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: Unable to load the executable")
