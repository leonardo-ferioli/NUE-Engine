# NUE upscale module: the providers behind include/nue/upscale.h (spatial shaders, FSR / XeSS / DLSS adapters). See README.md and docs/UPSCALING.md.
# Contract with the root CMakeLists.txt: sources are added with target_sources(nue_upscale_obj PRIVATE ...); libraries with target_link_libraries(nue_upscale_obj PUBLIC ...).
# The module is folded into libnue like nue_texture_obj. vendor_runtime.cpp contains no vendor code (it only looks for the runtime); an adapter built from a
# vendor SDK would be a separate optional plugin module, never part of this list.
target_sources(nue_upscale_obj PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/spatial.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/fsr_temporal.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/fsr2/fsr2.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/sgsr2.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/anf/anf.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/xess/xess.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/arm_asr/arm_asr.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/vendor_runtime.cpp")

# MetalFX: the Apple implementation (Objective-C++, ARC, MetalFX.framework weak-linked so libnue still loads before macOS 13 / iOS 16); elsewhere the
# registered stub. OBJCXX is enabled by the root CMakeLists on Apple; source properties are directory scoped and nue_upscale_obj lives in the root directory.
if(APPLE)
    target_sources(nue_upscale_obj PRIVATE "${CMAKE_CURRENT_LIST_DIR}/metalfx/metalfx.mm")
    set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/metalfx/metalfx.mm" TARGET_DIRECTORY nue_upscale_obj APPEND PROPERTY COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(nue_upscale_obj PUBLIC "-framework Foundation" "-framework Metal" "-weak_framework MetalFX")
else()
    target_sources(nue_upscale_obj PRIVATE "${CMAKE_CURRENT_LIST_DIR}/metalfx/metalfx_other.cpp")
endif()

# With the graphics module the spatial providers draw with bgfx: its public headers, not its libraries (those are linked into nue itself, cmake/NueGfx.cmake).
# The bgfx targets are created later in the root CMakeLists.txt; generator expressions are evaluated at generate time, when they exist.
if(NUE_WITH_GFX)
    target_include_directories(nue_upscale_obj PRIVATE
        "$<TARGET_PROPERTY:bgfx,INTERFACE_INCLUDE_DIRECTORIES>"
        "$<TARGET_PROPERTY:bx,INTERFACE_INCLUDE_DIRECTORIES>"
        "$<TARGET_PROPERTY:bimg,INTERFACE_INCLUDE_DIRECTORIES>")
    target_compile_definitions(nue_upscale_obj PRIVATE "$<TARGET_PROPERTY:bx,INTERFACE_COMPILE_DEFINITIONS>")
    if(MSVC)
        target_compile_definitions(nue_upscale_obj PRIVATE __STDC_LIMIT_MACROS __STDC_FORMAT_MACROS __STDC_CONSTANT_MACROS)
    endif()
endif()

# Vendor runtimes: Intel's libxess.dll (Windows x64) and Qualcomm's libanf.so (Android arm64-v8a), unmodified binaries under their own licences
# (runtimes/*/LICENSE.txt; src/upscale/README.md), kept in runtimes/ (the user's decision, 2026-12-15). libnue loads
# them at run time from next to the executable (XeSS) or from the APK (ANF); it never links them. When present, `cmake --install` puts them next to libnue
# with their licence files and the GPU tests get libxess.dll next to them; when absent, nothing changes.
set(NUE_UPSCALE_XESS_DLL "${CMAKE_CURRENT_LIST_DIR}/runtimes/xess/win-x64/libxess.dll" CACHE INTERNAL "Intel XeSS runtime (Windows x64)")
set(NUE_UPSCALE_ANF_SO "${CMAKE_CURRENT_LIST_DIR}/runtimes/anf/jniLibs/arm64-v8a/libanf.so" CACHE INTERNAL "Qualcomm ANF runtime (Android arm64-v8a)")
if(NUE_INSTALL)
    include(GNUInstallDirs)
    if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${NUE_UPSCALE_XESS_DLL}")
        install(FILES "${NUE_UPSCALE_XESS_DLL}" DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(FILES "${CMAKE_CURRENT_LIST_DIR}/runtimes/xess/LICENSE.txt" "${CMAKE_CURRENT_LIST_DIR}/runtimes/xess/third-party-programs.txt"
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/xess)
    elseif(ANDROID AND CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a" AND EXISTS "${NUE_UPSCALE_ANF_SO}")
        install(FILES "${NUE_UPSCALE_ANF_SO}" DESTINATION ${CMAKE_INSTALL_LIBDIR})
        install(FILES "${CMAKE_CURRENT_LIST_DIR}/runtimes/anf/LICENSE.txt" DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/anf)
    endif()
endif()

# The module's tests (tests/upscale, owner: this module), like src/assets adds tests/assets.
if(NUE_BUILD_TESTS AND EXISTS "${PROJECT_SOURCE_DIR}/tests/upscale/CMakeLists.txt")
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/upscale" "${CMAKE_BINARY_DIR}/tests_upscale")
endif()
