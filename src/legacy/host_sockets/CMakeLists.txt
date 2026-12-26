if(WIN32)
    set(NUE_HOST_SOCKETS_SYSTEM ws2_32 iphlpapi)
endif()
nue_ppc_part(host_sockets LINK ${NUE_HOST_SOCKETS_SYSTEM})
