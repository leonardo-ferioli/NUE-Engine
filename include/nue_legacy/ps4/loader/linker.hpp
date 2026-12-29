// Relocations of an image in memory. The code is never run, but it is data that the recompiled code reads: slots of the global offset table, tables of virtual functions,
// pointers. Who a symbol is, the caller says: the title's other modules and the layer's libraries (src/legacy/ps4/bridge/process). A symbol that the image defines is its own.
#pragma once
#include "nue_legacy/ps4/loader/module_file.hpp"

#include <functional>

namespace nue::legacy::ps4::loader {

struct Placement {
    uint64_t base = 0;                   // where the image is: the address of ModuleFile::lowest
    uint32_t tls_module = 0;             // its own number, 0 without thread-local storage
    uint64_t tls_offset = 0;             // distance of its block below the thread pointer
};
struct TlsPlace { uint32_t module = 0; uint64_t offset = 0; uint64_t below = 0; };       // number of the module, offset inside its block, distance of the block
struct Resolver {
    // Of a function or of data; for what nobody provides a stub that says its name when it is called. 0 is the right answer for a weak symbol that nobody has, and an error
    // for any other. Asked once for each symbol.
    std::function<uint64_t(const Symbol& import)> address;
    std::function<bool(const Symbol& import, TlsPlace& out)> tls;        // of a thread-local variable of another image; false: nobody has it
};

// Applies every relocation of `module`, which copy_image has written at placement.base: once, because those of thread-local storage add to what is there. False with `error`
// for one of a kind that is not known, that points outside, or whose symbol nobody has; the image is then half done.
bool relocate(const ModuleFile& module, const Placement& placement, const Resolver& resolver, std::string& error);

}  // namespace nue::legacy::ps4::loader
