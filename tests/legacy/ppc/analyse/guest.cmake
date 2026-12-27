# A program without symbols, recompiled without configuration, and run; and once more with registers in locals, whose passes trust the extents that the analysis found.
set(here "${CMAKE_CURRENT_LIST_DIR}")
foreach(cpu 750 cell)
    nue_ppc_guest_test(nue_test_legacy_ppc_analyse_run_${cpu} GUEST "${here}/make_${cpu}.cpp" TEST "${here}/run.cpp" LINK nue_ppc_tools)
    nue_ppc_guest_test(nue_test_legacy_ppc_analyse_locals_${cpu} GUEST "${here}/make_${cpu}.cpp" TEST "${here}/run.cpp" OPTIONS "${here}/locals.toml" LINK nue_ppc_tools)
endforeach()
# What the analysis says of single programs: next to test_analyse.cpp.
if(TARGET nue_ppc_tools)
    foreach(part switches constants size)
        nue_ppc_test(nue_test_legacy_ppc_analyse_${part} "${here}/${part}.cpp" LINK nue_ppc_tools)
        target_include_directories(nue_test_legacy_ppc_analyse_${part} PRIVATE "${NUE_PPC_TEST_FOLDER}")
    endforeach()
endif()
