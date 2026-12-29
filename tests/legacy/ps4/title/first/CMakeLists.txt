# The first title: make_first writes eboot.bin and helper.prx, nue_x64_recomp translates both, run_first loads them over the system layer and runs them
# from their entry point.
#   nue_test_legacy_ps4_first_title                 the whole of it, and ..._fast with the registers in C++ variables (the recompiler's --fast)
#   ..._without_helper  ..._without_helper_names    the program alone: it stops at the call, and the message names the function (its hash, or its name if there
#                                                   is a list)
# The recompiler gets the files and nothing else: no configuration says where their functions are.
set(_images "${CMAKE_CURRENT_BINARY_DIR}/images")
file(MAKE_DIRECTORY "${_images}")
add_executable(nue_ps4_make_first make_first.cpp)
target_include_directories(nue_ps4_make_first PRIVATE "${NUE_PS4_ROOT}/tests/legacy/ps4" "${NUE_PS4_ROOT}/tests/legacy/x64" "${NUE_PS4_ROOT}/include")
target_link_libraries(nue_ps4_make_first PRIVATE nue_x64_zydis)
target_compile_features(nue_ps4_make_first PRIVATE cxx_std_20)
add_custom_command(OUTPUT "${_images}/eboot.bin" "${_images}/helper.prx"
    COMMAND nue_ps4_make_first "${_images}" DEPENDS nue_ps4_make_first COMMENT "ps4: writing the first title" VERBATIM)

set(_first nue_test_legacy_ps4_first_title)
foreach(_kind "" "_fast")
    set(_code "${CMAKE_CURRENT_BINARY_DIR}/code${_kind}")
    file(MAKE_DIRECTORY "${_code}")
    set(_arguments)
    if(_kind)
        set(_arguments ARGUMENTS --fast)
    endif()
    nue_x64_recompile(_program eboot "${_images}/eboot.bin" "${_code}" ${_arguments})
    nue_x64_recompile(_helper helper "${_images}/helper.prx" "${_code}" ${_arguments})
    add_executable(${_first}${_kind} run_first.cpp ${_program} ${_helper})
    target_include_directories(${_first}${_kind} PRIVATE "${NUE_PS4_ROOT}/tests" "${_code}")
    target_link_libraries(${_first}${_kind} PRIVATE nue_legacy_ps4_system)
    nue_x64_generated_options(${_first}${_kind})
    add_test(NAME ${_first}${_kind} COMMAND ${_first}${_kind} "${_images}")
    set_tests_properties(${_first}${_kind} PROPERTIES TIMEOUT 120)
endforeach()
add_dependencies(${_first}_fast ${_first})              # both need the images: with generators that are not Ninja only one of them may write them
add_test(NAME ${_first}_without_helper COMMAND ${_first} "${_images}" without-helper)
add_test(NAME ${_first}_without_helper_names COMMAND ${_first} "${_images}" without-helper names)
set_tests_properties(${_first}_without_helper ${_first}_without_helper_names PROPERTIES TIMEOUT 120)
