# The recompiler's --fast (registers in C++ variables, src/legacy/x64/recomp/notes/speed.md): the guest of pipeline/ and every list of instructions/ once more,
# with the same test sources, then what those cannot show: many instructions one after the other (sequences) and what the option is for (benchmark).
#   nue_test_legacy_x64_fast_pipeline     ..._fast_<family>     ..._fast_text     ..._fast_sequences     ..._fast_benchmark
# guest.bin and the cases are made by the two folders beside this one, so each program here waits for theirs.
get_filename_component(_tests "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(_made "${CMAKE_CURRENT_BINARY_DIR}/.." ABSOLUTE)
set(_files "")                                         # of generated code: patterns for check_text.cmake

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
list(APPEND _files "${_out}/guest_0000.cpp")

# ---- single instructions
# An x86-64 host asks its own processor, as instructions/ does. The others ask the ordinary translation of the same case, which the job `compare` of
# legacy-x64.yml holds against a processor: judge_plain.cpp stands in for judge.cpp and native.cpp, and the cases are translated a second time under the name
# `plain`.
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
    list(APPEND _files "${_out}/fast/cases_0000.cpp")
endforeach()

# ---- sequences and benchmark: guests of their own, by both translations
add_executable(nue_x64_make_sequences make_sequences.cpp)
add_executable(nue_x64_make_benchmark make_benchmark.cpp)
foreach(_maker nue_x64_make_sequences nue_x64_make_benchmark)
    target_include_directories(${_maker} PRIVATE "${_tests}")
    target_link_libraries(${_maker} PRIVATE nue_x64_zydis)
    target_compile_features(${_maker} PRIVATE cxx_std_20)
endforeach()

set(_out "${CMAKE_CURRENT_BINARY_DIR}/sequences")
file(MAKE_DIRECTORY "${_out}")
set(_all "")
foreach(abi sysv win64)
    add_custom_command(OUTPUT "${_out}/${abi}.bin" "${_out}/${abi}.toml" "${_out}/${abi}_functions.h"
        COMMAND nue_x64_make_sequences "${_out}" ${abi} DEPENDS nue_x64_make_sequences COMMENT "x64: writing random functions (${abi})" VERBATIM)
    nue_x64_recompile(_plain plain_${abi} "${_out}/${abi}.bin" "${_out}" CONFIG "${_out}/${abi}.toml")
    nue_x64_recompile(_code fast_${abi} "${_out}/${abi}.bin" "${_out}" CONFIG "${_out}/${abi}.toml" ARGUMENTS --fast)
    list(APPEND _all ${_plain} ${_code} "${_out}/${abi}_functions.h")
endforeach()
add_executable(nue_test_legacy_x64_fast_sequences test_sequences.cpp ${_all})
target_include_directories(nue_test_legacy_x64_fast_sequences PRIVATE "${NUE_X64_ROOT}/tests" "${_tests}" "${_out}")
target_link_libraries(nue_test_legacy_x64_fast_sequences PRIVATE nue_legacy_x64)
nue_x64_generated_options(nue_test_legacy_x64_fast_sequences)
add_test(NAME nue_test_legacy_x64_fast_sequences COMMAND nue_test_legacy_x64_fast_sequences "${_out}")

set(_out "${CMAKE_CURRENT_BINARY_DIR}/benchmark")
file(MAKE_DIRECTORY "${_out}")
add_custom_command(OUTPUT "${_out}/benchmark.bin" "${_out}/benchmark.toml" "${_out}/unordered.toml" "${_out}/benchmark_places.h"
    COMMAND nue_x64_make_benchmark "${_out}" DEPENDS nue_x64_make_benchmark COMMENT "x64: writing the guest of the benchmark" VERBATIM)
nue_x64_recompile(_plain plain "${_out}/benchmark.bin" "${_out}" CONFIG "${_out}/benchmark.toml")
nue_x64_recompile(_code fast "${_out}/benchmark.bin" "${_out}" CONFIG "${_out}/benchmark.toml" ARGUMENTS --fast)
nue_x64_recompile(_unordered unordered "${_out}/benchmark.bin" "${_out}" CONFIG "${_out}/unordered.toml" ARGUMENTS --fast)
add_executable(nue_test_legacy_x64_fast_benchmark benchmark.cpp ${_plain} ${_code} ${_unordered} "${_out}/benchmark_places.h")
target_include_directories(nue_test_legacy_x64_fast_benchmark PRIVATE "${NUE_X64_ROOT}/tests" "${_tests}" "${_out}")
target_link_libraries(nue_test_legacy_x64_fast_benchmark PRIVATE nue_legacy_x64)
nue_x64_generated_options(nue_test_legacy_x64_fast_benchmark)
add_test(NAME nue_test_legacy_x64_fast_benchmark COMMAND nue_test_legacy_x64_fast_benchmark)
set_tests_properties(nue_test_legacy_x64_fast_sequences nue_test_legacy_x64_fast_benchmark PROPERTIES TIMEOUT 300)

# ---- the text itself: the pass is allowed to leave a function as it was, but none of these gives it a reason
list(APPEND _files "${CMAKE_CURRENT_BINARY_DIR}/sequences/fast_*_0000.cpp" "${CMAKE_CURRENT_BINARY_DIR}/benchmark/fast_0000.cpp")
list(JOIN _files "|" _files)
add_test(NAME nue_test_legacy_x64_fast_text COMMAND ${CMAKE_COMMAND} "-DFILES=${_files}" -P "${CMAKE_CURRENT_LIST_DIR}/check_text.cmake")
