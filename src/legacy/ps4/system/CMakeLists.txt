# legacy_ps4_system: the console's system for a recompiled title. -DNUE_WITH_LEGACY_PS4_SYSTEM=ON. See README.md. One folder per subject, each with its own list of functions
# (add_<folder>() in module.hpp, called by module.cpp); a new one is its folder and its line there.
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
nue_ps4_module(system LIBRARIES nue_legacy_ps4_bridge)
# decoders of movies and pictures that are not ours, and what media/ links: static libraries linked into this one
include("${CMAKE_CURRENT_LIST_DIR}/media/sources.cmake" OPTIONAL)
include("${CMAKE_CURRENT_LIST_DIR}/media/h264/sources.cmake" OPTIONAL)
