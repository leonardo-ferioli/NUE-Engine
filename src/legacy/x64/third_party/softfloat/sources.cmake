# Berkeley SoftFloat 3e, the part that calculates in the 80-bit format of the x87 unit, compiled into nue_legacy_x64 (its CMakeLists.txt includes this file). See README.md.
file(GLOB NUE_X64_SOFTFLOAT CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/source/*.c" "${CMAKE_CURRENT_LIST_DIR}/source/8086/*.c" "${CMAKE_CURRENT_LIST_DIR}/nue/*.c")
target_sources(nue_legacy_x64 PRIVATE ${NUE_X64_SOFTFLOAT})
# Its headers for its own files only: they have common names (platform.h) and types that are the compiler's on ARM (float32_t).
set_source_files_properties(${NUE_X64_SOFTFLOAT} PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_LIST_DIR}/nue;${CMAKE_CURRENT_LIST_DIR}/source/include;${CMAKE_CURRENT_LIST_DIR}/source/8086"
    COMPILE_OPTIONS "-w")
