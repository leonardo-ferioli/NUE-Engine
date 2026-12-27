# nue_legacy_ps2_audio: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(ps2_audio ps2 "audio" PUBLIC nue_legacy_mips nue_legacy_spu PRIVATE nue_legacy_host_sound nue::audio)
