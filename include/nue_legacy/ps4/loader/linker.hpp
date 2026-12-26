// Relocations of an image in memory. The code is never run, but it is data that the recompiled code reads: slots of the global offset table, tables of virtual functions,
// pointers. Who a symbol is, the caller says.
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
    std::function<uint64_t(const Symbol& import)> address;               // of a function or of data; never 0 for what can be called: a stub that says its name
    std::function<bool(const Symbol& import, TlsPlace& out)> tls;        // of a thread-local variable of another image
};

// Applies every relocation of `module`, which copy_image has written at placement.base. False with `error` for one of a kind that is not known or that points outside.
bool relocate(const ModuleFile& module, const Placement& placement, const Resolver& resolver, std::string& error);

}  // namespace nue::legacy::ps4::loader
