# legacy_ps4_audio: the sound of a recompiled title. -DNUE_WITH_LEGACY_PS4_AUDIO=ON. See README.md. One folder per library of the console, and codecs/; code that is not ours is
# in third_party/, each with its licence (docs/THIRD_PARTY_PS4.md).
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
nue_ps4_module(audio LIBRARIES nue_legacy_ps4_bridge nue::audio)
# decoders that are not ours: a static library linked into this one
include("${CMAKE_CURRENT_LIST_DIR}/third_party/sources.cmake" OPTIONAL)
