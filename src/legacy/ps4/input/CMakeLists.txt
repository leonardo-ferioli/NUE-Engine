# legacy_ps4_input: the controllers of a recompiled title. -DNUE_WITH_LEGACY_PS4_INPUT=ON. See README.md.
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
nue_ps4_module(input LIBRARIES nue_legacy_ps4_bridge)
