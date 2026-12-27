# Recompiled code and the assembler against what others wrote or measured. README.md of this folder says who.
set(here "${CMAKE_CURRENT_LIST_DIR}")
if(TARGET nue_ppc_tools)
    nue_ppc_test(nue_test_legacy_ppc_conformance_assembler "${here}/assembler.cpp" LINK nue_ppc_tools)

    # The interpreter of pureikyubu as it is, and what it needs around it. Only these tests link it.
    set(pureikyubu "${NUE_PPC_TEST_FOLDER}/third_party/pureikyubu")
    add_library(nue_test_ppc_pureikyubu STATIC "${pureikyubu}/gekkoc.cpp" "${pureikyubu}/gekkodec.cpp" "${here}/gekko/reference.cpp")
    nue_ppc_options(nue_test_ppc_pureikyubu)
    target_include_directories(nue_test_ppc_pureikyubu PRIVATE "${here}/gekko/stub" "${NUE_PPC_TEST_FOLDER}")
    target_include_directories(nue_test_ppc_pureikyubu SYSTEM PRIVATE "${pureikyubu}")
    set_source_files_properties("${pureikyubu}/gekkoc.cpp" "${pureikyubu}/gekkodec.cpp" PROPERTIES COMPILE_OPTIONS "-w")
endif()

# Every instruction of the 750 family that is not a system's, with the options as they are and with exact_single.
set(parts "${here}/gekko/run.cpp" "${here}/gekko/states.cpp" "${here}/gekko/differences.cpp")
nue_ppc_guest_test(nue_test_legacy_ppc_conformance_gekko GUEST "${here}/gekko/make.cpp" TEST ${parts} OPTIONS "${here}/gekko/options.toml" FILES 4 LINK nue_ppc_tools nue_test_ppc_pureikyubu)
nue_ppc_guest_test(nue_test_legacy_ppc_conformance_gekko_exact GUEST "${here}/gekko/make.cpp" TEST ${parts} OPTIONS "${here}/gekko/exact.toml" FILES 4 LINK nue_ppc_tools nue_test_ppc_pureikyubu)
if(TARGET nue_test_legacy_ppc_conformance_gekko_exact)
    target_compile_definitions(nue_test_legacy_ppc_conformance_gekko_exact PRIVATE NUE_CONFORMANCE_EXACT=1)
endif()

# Known answers of the Cell's instructions, after ps3recomp.
nue_ppc_guest_test(nue_test_legacy_ppc_conformance_cell GUEST "${here}/cell/make.cpp" TEST "${here}/cell/run.cpp" OPTIONS "${here}/cell/options.toml" LINK nue_ppc_tools)

# Results recorded on a Wii U, read from a checkout of decaf-emu: `recorded` is skipped where NUE_DECAF_TESTS does not name it.
nue_ppc_guest_test(nue_test_legacy_ppc_conformance_decaf GUEST "${here}/decaf/make.cpp" TEST "${here}/decaf/run.cpp" OPTIONS "${here}/decaf/options.toml" LINK nue_ppc_tools CASES reader recorded)
