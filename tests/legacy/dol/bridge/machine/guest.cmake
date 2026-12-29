# The options are those a port gives its game; passes.toml adds the ones that keep registers in locals.
nue_ppc_guest_test(nue_test_legacy_dol_bridge_reach GUEST "${CMAKE_CURRENT_LIST_DIR}/make.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
    OPTIONS "${CMAKE_CURRENT_LIST_DIR}/options.toml" LINK nue_legacy_dol_bridge)
nue_ppc_guest_test(nue_test_legacy_dol_bridge_reach_passes GUEST "${CMAKE_CURRENT_LIST_DIR}/make.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp"
    OPTIONS "${CMAKE_CURRENT_LIST_DIR}/passes.toml" LINK nue_legacy_dol_bridge)
