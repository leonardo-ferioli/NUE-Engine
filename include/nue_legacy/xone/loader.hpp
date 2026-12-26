// Loads the images (x86-64 PE files) of a recompiled title and starts it.
//
//   configure(config);                                              // system.hpp
//   ImageOptions dll{"Library.dll", library_functions, library_function_count, &library_image};
//   load_image(bytes, size, dll, &error);                           // the libraries that come with the title, before the program
//   const Image* title = load_image(...);
//   start_title(*title);                                            // its own thread: the host's main thread is free for the window
//   while (!wait_title(0, &code)) pump_events();
//
// The code of the image is never run: it is there because programs keep constants, jump tables and strings next to it.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <string>
#include <vector>

namespace nue::legacy::xone {

struct ImageOptions {
    const char* name = "";                  // file name with extension: what the import tables of other images say
    const X64Entry* functions = nullptr;    // <name>_functions of the generated code
    uint32_t function_count = 0;
    uint64_t* image_variable = nullptr;     // <name>_image of the generated code: gets the address
};
struct RuntimeFunction { uint32_t begin, end, unwind; };            // .pdata
struct Image {
    std::string name;
    uint64_t base = 0, size = 0;
    uint64_t entry = 0;                     // address; 0 when there is none
    uint64_t stack_reserve = 0;
    bool library = false;                   // a DLL
    const RuntimeFunction* unwind = nullptr;
    uint32_t unwind_count = 0;
    std::vector<uint64_t> tls_callbacks;
    uint32_t tls_index = ~0u;
};

// Null when the file is not an x86-64 image or does not fit in memory: `error` says why. Images stay loaded until the process ends.
const Image* load_image(const void* file, size_t bytes, const ImageOptions& options, std::string* error);
const Image* load_image_file(const char* path, const ImageOptions& options, std::string* error);        // a path of NUE's virtual file system

const Image* image_of(uint64_t address);                                                                // null outside every image
const RuntimeFunction* find_runtime_function(uint64_t address, const Image** image = nullptr);          // the unwind entry that covers an address

bool start_title(const Image& program);     // entry points of the libraries, thread-local storage callbacks, then the program's entry point
bool wait_title(uint32_t milliseconds, int* code);      // true when that thread has ended. A program normally ends through exit_title

}  // namespace nue::legacy::xone
