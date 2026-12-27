# Three processors: the Espresso has a second set of numbers for the GQRs.
foreach(cpu IN ITEMS gekko espresso cell)
    nue_ppc_guest_test(nue_test_legacy_ppc_system_${cpu} GUEST "${CMAKE_CURRENT_LIST_DIR}/make_${cpu}.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" LINK nue_ppc_tools)
endforeach()
