// What the three files that read PE images share: pe.cpp (headers and the loader's tables), pdata.cpp (functions), frame_handler.cpp (what the exception
// tables name). What the rest of the tool sees is image.h.
#pragma once
#include "image.h"

#include <string>

namespace nue::x64recomp {

// An entry of .pdata.
struct RuntimeFunction { uint32_t begin = 0, end = 0, unwind = 0; };
static_assert(sizeof(RuntimeFunction) == 12);

// The head of an UNWIND_INFO, and the place behind its unwind codes.
struct UnwindInfo {
    enum : uint8_t { kHandlesExceptions = 1, kHandlesUnwinding = 2, kChained = 4 };
    uint8_t version = 0, flags = 0;
    uint64_t after = 0;              // kChained: the RuntimeFunction it goes on in. kHandles...: 4 bytes, the RVA of the handler, and then its own data
};
bool read_unwind_info(const Image& image, uint64_t rva, UnwindInfo& out);              // pdata.cpp

// Sets `error` and answers false, so that a reader can `return` it. `rva`: where in the image, unless kNone.
bool damaged(std::string& error, const char* what, uint64_t rva = kNone);              // pe.cpp

// For the functions in image.unwind that have a handler: blocks and destructors that .pdata does not have go to image.initializers, the places where a function
// goes on after a catch or an __except to image.resume_points. It needs image.unwind sorted, and image.imports: the name of an import says what a handler is.
bool read_frame_handlers(Image& image, std::string& error);                            // frame_handler.cpp

}  // namespace nue::x64recomp
