# NUE upscale module: the providers behind include/nue/upscale.h (spatial shaders, FSR / XeSS / DLSS adapters). See README.md and docs/UPSCALING.md.
# Contract with the root CMakeLists.txt: sources are added with target_sources(nue_upscale_obj PRIVATE ...); libraries with target_link_libraries(nue_upscale_obj PUBLIC ...).
# The module is folded into libnue like nue_texture_obj; providers that need a vendor SDK are separate optional plugin modules, never part of this list.
target_sources(nue_upscale_obj PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/bilinear.cpp")
