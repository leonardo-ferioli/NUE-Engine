# Gets the two test images, for the test in this folder:
#
#   cmake -DTO=<folder> -P tests/legacy/arm/a32/roms/fetch.cmake
#
# jsmolka/gba-tests, MIT. They are not in the tree because a cartridge's header holds a picture of Nintendo's. A file that is not the one of that commit is an error.
if(NOT TO)
    message(FATAL_ERROR "cmake -DTO=<folder> -P fetch.cmake")
endif()
set(from "https://raw.githubusercontent.com/jsmolka/gba-tests/a7113b67e63f83a9b321696ddd7042ccfad6c881")
foreach(image "arm 77ee88662552bdc885c1080c0172ff119d54db791bd73b21808cf1ff1fe5b40e" "thumb b5cb2291df4ab314b31c598acd9bff2ccfa0b38efff29daadfe97422ce369b67")
    separate_arguments(image)
    list(GET image 0 name)
    list(GET image 1 hash)
    file(DOWNLOAD "${from}/${name}/${name}.gba" "${TO}/${name}.gba" EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON STATUS status)
    list(GET status 0 code)
    if(code)
        file(REMOVE "${TO}/${name}.gba")
        message(FATAL_ERROR "${name}.gba: ${status}")
    endif()
    message(STATUS "${TO}/${name}.gba")
endforeach()
