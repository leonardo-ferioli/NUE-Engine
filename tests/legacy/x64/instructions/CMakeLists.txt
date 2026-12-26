# Single instructions, with this machine's own processor as the judge. One program per family of instructions:
#   cases_<family>.cpp  lists the forms          make_cases  assembles them, one small function each, and writes the list
#   nue_x64_recomp      translates them          run_cases   runs each translation and the same bytes on the processor from the same random states, and compares
# Hosts that are not x86-64 have no judge of their own: they compare with a recording of one (judge.hpp; CI makes it), and without it the test reports itself as skipped.
# A family is added by its cases_<family>.cpp alone.
file(GLOB NUE_X64_CASES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/cases_*.cpp")
foreach(source IN LISTS NUE_X64_CASES)
    get_filename_component(family "${source}" NAME_WE)
    string(REPLACE "cases_" "" family "${family}")
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/${family}")
    file(MAKE_DIRECTORY "${_out}/code")
    add_executable(nue_x64_make_cases_${family} make_cases.cpp "${source}")
    target_include_directories(nue_x64_make_cases_${family} PRIVATE "${NUE_X64_ROOT}/tests/legacy/x64")
    target_link_libraries(nue_x64_make_cases_${family} PRIVATE nue_x64_recomp_core)
    add_custom_command(OUTPUT "${_out}/cases.bin" "${_out}/cases.toml" "${_out}/cases.inc"
        COMMAND nue_x64_make_cases_${family} "${_out}" DEPENDS nue_x64_make_cases_${family} COMMENT "x64: assembling the ${family} cases" VERBATIM)
    nue_x64_recompile(_code cases "${_out}/cases.bin" "${_out}/code" CONFIG "${_out}/cases.toml")
    add_executable(nue_test_legacy_x64_instructions_${family} run_cases.cpp judge.cpp native.cpp ${_code} "${_out}/cases.inc")
    target_include_directories(nue_test_legacy_x64_instructions_${family} PRIVATE "${NUE_X64_ROOT}/tests" "${NUE_X64_ROOT}/tests/legacy/x64" "${_out}" "${_out}/code")
    target_link_libraries(nue_test_legacy_x64_instructions_${family} PRIVATE nue_legacy_x64)
    target_compile_definitions(nue_test_legacy_x64_instructions_${family} PRIVATE "NUE_X64_FAMILY=\"${family}\"")
    nue_x64_generated_options(nue_test_legacy_x64_instructions_${family})
    add_test(NAME nue_test_legacy_x64_instructions_${family} COMMAND nue_test_legacy_x64_instructions_${family})
    set_tests_properties(nue_test_legacy_x64_instructions_${family} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
