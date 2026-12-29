# Once as the recompiler writes it, and once with the registers of a function in locals: there an interrupt at a loop finds older numbers in the context.
nue_ppc_guest_test(nue_test_legacy_dol_bridge_taken GUEST "${CMAKE_CURRENT_LIST_DIR}/make.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
    OPTIONS "${CMAKE_CURRENT_LIST_DIR}/options.toml" LINK nue_legacy_dol_bridge)
nue_ppc_guest_test(nue_test_legacy_dol_bridge_taken_passes GUEST "${CMAKE_CURRENT_LIST_DIR}/make.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
    OPTIONS "${CMAKE_CURRENT_LIST_DIR}/passes.toml" LINK nue_legacy_dol_bridge)
