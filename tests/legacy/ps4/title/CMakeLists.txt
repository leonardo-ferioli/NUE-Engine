# Titles made by the tests: written as executables of the console, recompiled, loaded and run from their entry point. Added by src/legacy/x64/consoles.cmake when the
# recompiler and the system layer are built.
#   first/   as little as a program can be: the loader, the bridge and one system function          whole/   every module that is built
get_filename_component(NUE_PS4_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
if(NUE_X64_HAS_TOOL)
    foreach(folder first whole)
        if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${folder}/CMakeLists.txt")
            add_subdirectory(${folder})
        endif()
    endforeach()
endif()
