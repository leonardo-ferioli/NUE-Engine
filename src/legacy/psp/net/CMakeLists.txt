# nue_legacy_psp_net: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(psp_net psp "net" PUBLIC nue_legacy_mips PRIVATE nue_legacy_host_sockets)
if(WIN32)
    target_link_libraries(nue_legacy_psp_net PRIVATE ws2_32)
endif()
