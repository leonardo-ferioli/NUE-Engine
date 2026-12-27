# nue_legacy_psp_loader: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_use_inflate()
nue_legacy_module(psp_loader psp "loader" PUBLIC nue_legacy_mips PRIVATE nue_legacy_inflate)
