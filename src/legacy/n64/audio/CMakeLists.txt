# nue_legacy_n64_audio: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(n64_audio n64 "audio" PUBLIC nue_legacy_n64_rsp PRIVATE nue_legacy_host_sound nue::audio)
