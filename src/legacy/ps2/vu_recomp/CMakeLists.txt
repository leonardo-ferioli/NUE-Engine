# nue_legacy_ps2_vu_recomp: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueVuGuest.cmake")
nue_legacy_module(ps2_vu_recomp ps2 "vu_recomp" PUBLIC nue_legacy_ps2_vu PRIVATE nue_mips_toml)
