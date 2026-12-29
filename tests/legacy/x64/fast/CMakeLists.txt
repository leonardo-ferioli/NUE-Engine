# The recompiler's --fast (registers in C++ variables, src/legacy/x64/recomp/notes/speed.md): the guest of pipeline/ and every list of instructions/ once more, with the same
# test sources, then what those cannot show: many instructions one after the other (sequences) and what the option is for (benchmark).
#   nue_test_legacy_x64_fast_pipeline     ..._fast_<family>     ..._fast_text     ..._fast_sequences     ..._fast_benchmark
# guest.bin and the cases are made by the two folders beside this one, so each program here waits for theirs.
get_filename_component(_tests "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(_made "${CMAKE_CURRENT_BINARY_DIR}/.." ABSOLUTE)
set(_folders "")                                       # with generated code that has to be free of functions the pass gave up on

# ---- whole functions
set(_from "${_made}/pipeline/guest")
set(_out "${CMAKE_CURRENT_BINARY_DIR}/pipeline")
file(MAKE_DIRECTORY "${_out}")
nue_x64_recompile(_code guest "${_from}/guest.bin" "${_out}" CONFIG "${_from}/guest.toml" ARGUMENTS --fast DEPENDS nue_test_legacy_x64_pipeline)
add_executable(nue_test_legacy_x64_fast_pipeline "${_tests}/pipeline/test_pipeline.cpp" ${_code})
add_dependencies(nue_test_legacy_x64_fast_pipeline nue_test_legacy_x64_pipeline)
target_include_directories(nue_test_legacy_x64_fast_pipeline PRIVATE "${NUE_X64_ROOT}/tests" "${_tests}" "${_from}" "${_out}")
target_link_libraries(nue_test_legacy_x64_fast_pipeline PRIVATE nue_legacy_x64)
nue_x64_generated_options(nue_test_legacy_x64_fast_pipeline)
add_test(NAME nue_test_legacy_x64_fast_pipeline COMMAND nue_test_legacy_x64_fast_pipeline "${_from}/guest.bin")
set_tests_properties(nue_test_legacy_x64_fast_pipeline PROPERTIES TIMEOUT 120)
list(APPEND _folders "${_out}")

# ---- single instructions
# An x86-64 host asks its own processor, as instructions/ does. The others ask the ordinary translation of the same case, which the job `compare` of legacy-x64.yml holds
# against a processor: judge_plain.cpp stands in for judge.cpp and native.cpp, and the cases are translated a second time under the name `plain`.
file(GLOB _cases CONFIGURE_DEPENDS "${_tests}/instructions/cases_*.cpp")
foreach(source IN LISTS _cases)
    get_filename_component(family "${source}" NAME_WE)
    string(REPLACE "cases_" "" family "${family}")
    set(_from "${_made}/instructions/${family}")
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/${family}")
    set(_made_by nue_test_legacy_x64_instructions_${family})
    file(MAKE_DIRECTORY "${_out}/fast" "${_out}/plain")
    nue_x64_recompile(_code cases "${_from}/cases.bin" "${_out}/fast" CONFIG "${_from}/cases.toml" ARGUMENTS --fast DEPENDS ${_made_by})
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|x64")
        set(_judge "${_tests}/instructions/judge.cpp" "${_tests}/instructions/native.cpp")
    else()
        nue_x64_recompile(_plain plain "${_from}/cases.bin" "${_out}/plain" CONFIG "${_from}/cases.toml" DEPENDS ${_made_by})
        set(_judge judge_plain.cpp ${_plain})
    endif()
    set(_test nue_test_legacy_x64_fast_${family})
    add_executable(${_test} "${_tests}/instructions/run_cases.cpp" ${_judge} ${_code})
    add_dependencies(${_test} ${_made_by})
    target_include_directories(${_test} PRIVATE "${NUE_X64_ROOT}/tests" "${_tests}" "${_from}" "${_out}/fast" "${_out}/plain")
    target_link_libraries(${_test} PRIVATE nue_legacy_x64)
    target_compile_definitions(${_test} PRIVATE "NUE_X64_FAMILY=\"${family}\"")
    nue_x64_generated_options(${_test})
    add_test(NAME ${_test} COMMAND ${_test})
    set_tests_properties(${_test} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    list(APPEND _folders "${_out}/fast")
endforeach()

# ---- the text itself: the pass is allowed to leave a function as it was, but none of these gives it a reason
list(JOIN _folders "|" _folders)
add_test(NAME nue_test_legacy_x64_fast_text COMMAND ${CMAKE_COMMAND} "-DFOLDERS=${_folders}" -P "${CMAKE_CURRENT_LIST_DIR}/check_text.cmake")
