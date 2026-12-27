# nue_legacy_chd: see README.md. Sources and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file. third_party/ is a library of its own.
add_subdirectory(third_party)
nue_legacy_module(chd chd "" PUBLIC nue_legacy_disc PRIVATE nue_legacy_libchdr)
