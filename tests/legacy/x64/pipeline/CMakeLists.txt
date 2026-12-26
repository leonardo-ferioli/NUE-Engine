# End to end without a console file: make_guest writes a piece of x86-64 code and its configuration, nue_x64_recomp translates it, the C++ is compiled, test_pipeline runs it.
set(_out "${CMAKE_CURRENT_BINARY_DIR}/guest")
file(MAKE_DIRECTORY "${_out}/code")
add_executable(nue_x64_make_guest make_guest.cpp)
target_include_directories(nue_x64_make_guest PRIVATE "${NUE_X64_ROOT}/tests/legacy/x64")
target_link_libraries(nue_x64_make_guest PRIVATE nue_x64_zydis)
target_compile_features(nue_x64_make_guest PRIVATE cxx_std_20)
add_custom_command(OUTPUT "${_out}/guest.bin" "${_out}/guest.toml" "${_out}/guest_places.h" "${_out}/bad.bin"
    COMMAND nue_x64_make_guest "${_out}" DEPENDS nue_x64_make_guest COMMENT "x64: writing the test guest" VERBATIM)
nue_x64_recompile(_code guest "${_out}/guest.bin" "${_out}/code" CONFIG "${_out}/guest.toml")

add_executable(nue_test_legacy_x64_pipeline test_pipeline.cpp ${_code})
target_include_directories(nue_test_legacy_x64_pipeline PRIVATE "${NUE_X64_ROOT}/tests" "${NUE_X64_ROOT}/tests/legacy/x64" "${_out}" "${_out}/code")
target_link_libraries(nue_test_legacy_x64_pipeline PRIVATE nue_legacy_x64)
nue_x64_generated_options(nue_test_legacy_x64_pipeline)
add_test(NAME nue_test_legacy_x64_pipeline COMMAND nue_test_legacy_x64_pipeline "${_out}/guest.bin")

# What cannot be translated faithfully must end with an error, not with code that is wrong.
add_test(NAME nue_test_legacy_x64_bad_code COMMAND nue_x64_recomp "${_out}/bad.bin" --raw --name bad --out "${_out}/bad" --config "${CMAKE_CURRENT_LIST_DIR}/bad.toml")
add_test(NAME nue_test_legacy_x64_missing_file COMMAND nue_x64_recomp "${_out}/absent.bin" --name absent --out "${_out}/bad")
add_test(NAME nue_test_legacy_x64_bad_config COMMAND nue_x64_recomp "${_out}/bad.bin" --raw --name bad --out "${_out}/bad" --config "${CMAKE_CURRENT_LIST_DIR}/misspelt.toml")
set_tests_properties(nue_test_legacy_x64_bad_code PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: failing because of the problems above")
set_tests_properties(nue_test_legacy_x64_missing_file PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: Unable to load the executable")
set_tests_properties(nue_test_legacy_x64_bad_config PROPERTIES PASS_REGULAR_EXPRESSION "is not a key of this file")
