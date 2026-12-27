# nue_legacy_ps1_audio: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(ps1_audio ps1 "audio" PUBLIC nue_legacy_mips nue_legacy_spu PRIVATE nue_legacy_host_sound nue::audio)
