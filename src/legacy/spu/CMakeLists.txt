# nue_legacy_spu: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
# It has a sample decoder of its own (adpcm.hpp says why); only its test links nue::audio, to compare the two (tests/legacy/spu/guests_core_audio.cmake).
nue_legacy_module(spu spu "")
