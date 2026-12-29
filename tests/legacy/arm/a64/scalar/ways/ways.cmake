# Read by ../guest.cmake. What the analysis can say about a function and the first one never does: returns that may go elsewhere, jump tables, calls over a word, stubs, resume points. Here the
# analysis is written by hand, so this guest does not go through nue_arm_recomp: its generator links the recompiler's library and writes the code itself.
if(TARGET nue_arm_tools)
    set(a64_ways "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_arm_a64_ways.guest")
    file(MAKE_DIRECTORY "${a64_ways}")
    set(a64_ways_code "${a64_ways}/ways.0.cpp" "${a64_ways}/ways.module.cpp")
    add_executable(nue_test_legacy_arm_a64_ways_make "${NUE_ARM_GUEST}/ways/make.cpp")
    nue_arm_options(nue_test_legacy_arm_a64_ways_make)
    target_include_directories(nue_test_legacy_arm_a64_ways_make PRIVATE "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm" "${NUE_ARM_SOURCE_ROOT}/src/legacy/arm")
    target_link_libraries(nue_test_legacy_arm_a64_ways_make PRIVATE nue_arm_tools)
    add_custom_command(OUTPUT ${a64_ways_code} "${a64_ways}/ways.h" "${a64_ways}/ways_config.h"
        COMMAND nue_test_legacy_arm_a64_ways_make "${a64_ways}"
        COMMAND ${CMAKE_COMMAND} -E touch ${a64_ways_code} "${a64_ways}/ways.h" "${a64_ways}/ways_config.h"
        DEPENDS nue_test_legacy_arm_a64_ways_make COMMENT "nue_test_legacy_arm_a64_ways: its guest" VERBATIM)
    nue_arm_test(nue_test_legacy_arm_a64_ways "${NUE_ARM_GUEST}/ways/run.cpp" ${a64_ways_code} LINK nue_legacy_arm ARGUMENTS "${a64_ways}")
    target_include_directories(nue_test_legacy_arm_a64_ways PRIVATE "${a64_ways}")
    set_source_files_properties(${a64_ways_code} PROPERTIES COMPILE_OPTIONS "-Wno-unused-label;-Wno-unused-variable;-Wno-unused-value")
endif()
