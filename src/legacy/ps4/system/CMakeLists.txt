# legacy_ps4_system: the console's system for a recompiled title. -DNUE_WITH_LEGACY_PS4_SYSTEM=ON. See README.md. One folder per subject, each with its own list of functions
# (add_<folder>() in module.hpp, called by module.cpp); a new one is its folder and its line there.
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
nue_ps4_module(system LIBRARIES nue_legacy_ps4_bridge EXCLUDE tools)
# decoders of movies and pictures that are not ours, and what media/ links: static libraries linked into this one
include("${CMAKE_CURRENT_LIST_DIR}/media/sources.cmake" OPTIONAL)
include("${CMAKE_CURRENT_LIST_DIR}/media/h264/sources.cmake" OPTIONAL)

# nue_ps4_imports <eboot.bin or prx>...: what a title imports, and what the layer has of it. For the machine of whoever ports: it knows the modules that this build has.
if(NOT CMAKE_CROSSCOMPILING AND NOT ANDROID AND NOT IOS)
    add_executable(nue_ps4_imports "${CMAKE_CURRENT_LIST_DIR}/tools/imports.cpp")
    target_link_libraries(nue_ps4_imports PRIVATE nue_legacy_ps4_system)
    foreach(_other GFX AUDIO INPUT NET)
        if(NUE_WITH_LEGACY_PS4_${_other})
            string(TOLOWER "${_other}" _folder)                # their targets come after this folder: CMake looks for them when it has read everything
            target_link_libraries(nue_ps4_imports PRIVATE nue_legacy_ps4_${_folder})
            target_compile_definitions(nue_ps4_imports PRIVATE NUE_PS4_TOOL_HAS_${_other})
        endif()
    endforeach()
    unset(_other)
    unset(_folder)
    if(NUE_BUILD_TESTS)                                        # the test of process/ writes the image that the tool reads
        set(_image "${CMAKE_CURRENT_BINARY_DIR}/imports_test.prx")
        set_tests_properties(nue_test_legacy_ps4_system_process PROPERTIES FIXTURES_SETUP ps4_written_image ENVIRONMENT "NUE_PS4_WRITTEN_IMAGE=${_image}")
        add_test(NAME nue_test_legacy_ps4_system_imports COMMAND nue_ps4_imports "${_image}")
        set_tests_properties(nue_test_legacy_ps4_system_imports PROPERTIES FIXTURES_REQUIRED ps4_written_image TIMEOUT 60
            PASS_REGULAR_EXPRESSION "Total: 3 done, 1 accepted, 2 missing, 1 in the title's own files")
        unset(_image)
    endif()
endif()
