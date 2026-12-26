# legacy_ps4_net: the network of a recompiled title. -DNUE_WITH_LEGACY_PS4_NET=ON. See README.md.
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
nue_ps4_module(net LIBRARIES nue_legacy_ps4_bridge)
if(WIN32)
    target_link_libraries(nue_legacy_ps4_net PRIVATE ws2_32 iphlpapi)
endif()
