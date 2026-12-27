foreach(cpu 750 cell)
    nue_ppc_guest_test(nue_test_legacy_ppc_flat_${cpu} GUEST "${CMAKE_CURRENT_LIST_DIR}/guest_${cpu}.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
        OPTIONS "${CMAKE_CURRENT_LIST_DIR}/options.toml")
endforeach()
