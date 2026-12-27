# nue_legacy_ps2_net: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(ps2_net ps2 "net" PUBLIC nue_legacy_mips PRIVATE nue_legacy_host_sockets)
if(WIN32)
    target_link_libraries(nue_legacy_ps2_net PRIVATE ws2_32)
endif()
