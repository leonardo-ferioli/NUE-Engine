# The loads and stores on both kinds of processor, and the same again recompiled with slow_above.
nue_ppc_guest_test(nue_test_legacy_ppc_memory_750 GUEST "${CMAKE_CURRENT_LIST_DIR}/make_750.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" LINK nue_ppc_tools)
nue_ppc_guest_test(nue_test_legacy_ppc_memory_cell GUEST "${CMAKE_CURRENT_LIST_DIR}/make_cell.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" LINK nue_ppc_tools)
nue_ppc_guest_test(nue_test_legacy_ppc_memory_slow_750 GUEST "${CMAKE_CURRENT_LIST_DIR}/make_750.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" OPTIONS "${CMAKE_CURRENT_LIST_DIR}/slow.toml" LINK nue_ppc_tools)
nue_ppc_guest_test(nue_test_legacy_ppc_memory_slow_cell GUEST "${CMAKE_CURRENT_LIST_DIR}/make_cell.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" OPTIONS "${CMAKE_CURRENT_LIST_DIR}/slow.toml" LINK nue_ppc_tools)

# Stores to the write-gather pipe and immediates that a relocation fills: the analysis and the loader of a relocatable module say where they are, so here the test's
# own program does it and recompiles the guest itself. The code names guest_bases, which bases.h declares.
if(TARGET nue_ppc_tools)
    set(marked nue_test_legacy_ppc_memory_marked)
    set(marked_folder "${CMAKE_CURRENT_BINARY_DIR}/${marked}.guest")
    set(marked_code "${marked_folder}/code/guest.0.cpp" "${marked_folder}/code/guest.module.cpp")
    add_executable(${marked}_make "${CMAKE_CURRENT_LIST_DIR}/marked_make.cpp")
    nue_ppc_options(${marked}_make)
    target_include_directories(${marked}_make PRIVATE "${NUE_PPC_SOURCE_ROOT}/tests" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc")
    target_link_libraries(${marked}_make PRIVATE nue_ppc_tools)
    add_custom_command(OUTPUT ${marked_code} "${marked_folder}/code/guest.h" "${marked_folder}/code/ppc_config.h"
        COMMAND ${marked}_make "${marked_folder}"
        COMMAND ${CMAKE_COMMAND} -E touch ${marked_code} "${marked_folder}/code/guest.h" "${marked_folder}/code/ppc_config.h"
        DEPENDS ${marked}_make COMMENT "${marked}: recompiling its guest" VERBATIM)
    nue_ppc_test(${marked} "${CMAKE_CURRENT_LIST_DIR}/marked.cpp" ${marked_code} "${marked_folder}/code/guest.h" "${marked_folder}/code/ppc_config.h" LINK nue_legacy_ppc)
    target_include_directories(${marked} PRIVATE "${marked_folder}/code" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc")
    set_source_files_properties(${marked_code} PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/bases.h;-Wno-unused-variable" OBJECT_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/bases.h")
endif()
