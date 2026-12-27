# nue_legacy_host_sockets: see README.md. Sources, tools and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
if(WIN32)
    set(NUE_HOST_SOCKETS_SYSTEM ws2_32 iphlpapi)
endif()
nue_legacy_module(host_sockets host_sockets "" PRIVATE ${NUE_HOST_SOCKETS_SYSTEM})
