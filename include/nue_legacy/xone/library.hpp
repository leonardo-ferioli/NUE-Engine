// The console's libraries as tables of host functions: what the loader binds a title's imports to, and what LoadLibrary and GetProcAddress find.
//
//   static const Export kExports[] = {NUE_XONE_EXPORT("d3d11_x.dll", D3D11CreateDevice), NUE_XONE_ORDINAL("ws2_32.dll", 23, socket), ...};
//   add_library("d3d11_x.dll", kExports, std::size(kExports));
//
// An import nobody provides gets an address too: the program loads, and stops with the library's and the function's name when it calls it.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <cstddef>

namespace nue::legacy::xone {

enum class Status : uint8_t {
    Done,           // does what the console's does, within the differences the notes tell
    Accepted,       // answers what a title expects and does nothing (or says "offline", "not present")
    Missing         // stops the program when it is called
};
struct Export {
    const char* name;                   // as in the import table; data exports too
    uint16_t ordinal;                   // 0: by name only
    uint64_t (*address)();              // null when Missing
    Status status;
    const char* note;
};
#define NUE_XONE_EXPORT_AS(library, exported, function, status, note) \
    ::nue::legacy::xone::Export { exported, 0, [] { return ::nue::legacy::xone::host<&function>(library "!" exported); }, ::nue::legacy::xone::Status::status, note }
#define NUE_XONE_EXPORT(library, function) NUE_XONE_EXPORT_AS(library, #function, function, Done, "")
#define NUE_XONE_ACCEPTED(library, function, note) NUE_XONE_EXPORT_AS(library, #function, function, Accepted, note)
#define NUE_XONE_ORDINAL(library, number, function) \
    ::nue::legacy::xone::Export { #function, number, [] { return ::nue::legacy::xone::host<&function>(library "!" #function); }, ::nue::legacy::xone::Status::Done, "" }

// The table is kept, not copied. A second table for the same library adds to the first; the last one added wins. Names of libraries ignore case.
void add_library(const char* library, const Export* exports, size_t count);
void add_builtin_libraries();           // the layer's own (the loader calls it)

const Export* find_export(const char* library, const char* name);
const Export* find_export(const char* library, uint16_t ordinal);
bool has_library(const char* library);

// One function replaced by the host program: `address` from host<>() or of a recompiled function. For what a table cannot know, such as the program's own
// exception handling (_CxxThrowException, __CxxFrameHandler3, RaiseException). Before loading the image that imports it.
void override_import(const char* library, const char* name, uint64_t address);

// The address an import gets: override, table, or a stub that stops. `name` null: by ordinal.
uint64_t resolve_import(const char* library, const char* name, uint16_t ordinal);

void for_each_export(void (*visit)(void* user, const char* library, const Export& e), void* user);       // for the documentation and its test

}  // namespace nue::legacy::xone
