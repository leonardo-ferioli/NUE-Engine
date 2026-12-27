# nue_legacy_psp_system: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_use_inflate()
nue_legacy_module(psp_system psp "system" PUBLIC nue_legacy_psp_bridge nue_legacy_psp_loader nue_legacy_disc PRIVATE nue_legacy_inflate)
