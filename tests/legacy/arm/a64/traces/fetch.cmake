# Gets VIXL's recordings of every instruction, 100 MB, and the two files that say what they are of, for the test in this folder:
#
#   cmake -DTO=<folder> -P tests/legacy/arm/a64/traces/fetch.cmake
#
# Linaro/vixl, BSD-3-Clause. By git, at one commit: its name is the checksum of everything in it. A folder that has them already is left as it is.
if(NOT TO)
    message(FATAL_ERROR "cmake -DTO=<folder> -P fetch.cmake")
endif()
set(commit 59921852720418d0c27d443167af0df387f78f4e)
find_program(GIT git REQUIRED)
if(EXISTS "${TO}/${commit}")
    message(STATUS "${TO}: there already")
    return()
endif()
file(MAKE_DIRECTORY "${TO}")
foreach(step
        "init;--quiet"
        "remote;add;origin;https://github.com/Linaro/vixl"
        "sparse-checkout;set;--no-cone;/LICENCE;/test/aarch64/test-simulator-aarch64.cc;/test/aarch64/test-simulator-inputs-aarch64.h;/test/aarch64/traces/"
        "fetch;--quiet;--depth;1;--filter=blob:none;origin;${commit}"
        "-c;advice.detachedHead=false;checkout;--quiet;${commit}")
    execute_process(COMMAND "${GIT}" -C "${TO}" ${step} RESULT_VARIABLE status)
    if(status)
        message(FATAL_ERROR "git ${step}: ${status}")
    endif()
endforeach()
file(TOUCH "${TO}/${commit}")
message(STATUS "${TO}")
