foreach(cpu 750 cell)
    # Every form of branch.
    nue_ppc_guest_test(nue_test_legacy_ppc_flow_${cpu} GUEST "${CMAKE_CURRENT_LIST_DIR}/guest_${cpu}.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
        OPTIONS "${CMAKE_CURRENT_LIST_DIR}/options.toml" FILES 3)
    # Calls that return twice.
    nue_ppc_guest_test(nue_test_legacy_ppc_twice_${cpu} GUEST "${CMAKE_CURRENT_LIST_DIR}/twice_${cpu}.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/twice_run.cpp"
        OPTIONS "${CMAKE_CURRENT_LIST_DIR}/twice.toml")
endforeach()
# The files the recompiler writes.
if(TARGET nue_ppc_recomp)
    nue_ppc_test(nue_test_legacy_ppc_output "${CMAKE_CURRENT_LIST_DIR}/output.cpp" LINK nue_ppc_tools)
    target_include_directories(nue_test_legacy_ppc_output PRIVATE "${NUE_PPC_TEST_FOLDER}")
endif()
