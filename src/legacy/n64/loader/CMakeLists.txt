# nue_legacy_n64_loader: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(n64_loader n64 "loader" PUBLIC nue_legacy_mips PRIVATE nue_mips_toml)
