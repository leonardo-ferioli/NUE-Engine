// The console's system libraries as tables of host functions: what the images' imports are bound to, and what sceKernelDlsym finds.
//
//   static const Export kExports[] = {NUE_PS4_EXPORT(scePadInit), NUE_PS4_ACCEPTED(scePadResetLightBar, "no light bar"), NUE_PS4_MISSING("scePadGetFeatureReport")};
//   add_library("libScePad", "libScePad", kExports, std::size(kExports));
//
// A module is a file (libkernel), a library a set of names inside it (libkernel, libScePosix, libkernel_unity...). The same name in two libraries is two entries and may
// be two functions. Images ask by NID (nid.hpp), worked out from the names here. An import nobody provides gets an address too: the title loads, and stops with
// "libSceFoo!AbCdEfGhIjK is not implemented" when it calls it.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"
#include "nue_legacy/ps4/bridge/nid.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace nue::legacy::ps4 {

enum class Status : uint8_t {
    Done,           // does what the console's does, within the differences the notes tell
    Accepted,       // answers what a title expects and does nothing (or says "offline", "not connected")
    Missing         // stops the title when it is called; in a table so that the message has the name
};
struct Export {
    const char* name;                   // the real name; its NID is worked out
    uint64_t (*address)();              // null when Missing. Of a data export: where the data is
    Status status;
    const char* note;
    bool function = true;
};
#define NUE_PS4_EXPORT_AS(exported, function, status, note) \
    ::nue::legacy::ps4::Export { exported, [] { return ::nue::legacy::ps4::host<&function>(exported); }, ::nue::legacy::ps4::Status::status, note }
#define NUE_PS4_EXPORT(function) NUE_PS4_EXPORT_AS(#function, function, Done, "")
#define NUE_PS4_EXPORT_NOTE(function, note) NUE_PS4_EXPORT_AS(#function, function, Done, note)
#define NUE_PS4_ACCEPTED(function, note) NUE_PS4_EXPORT_AS(#function, function, Accepted, note)
#define NUE_PS4_MISSING(name) ::nue::legacy::ps4::Export { name, nullptr, ::nue::legacy::ps4::Status::Missing, "" }
#define NUE_PS4_DATA(name, variable) \
    ::nue::legacy::ps4::Export { name, [] { return reinterpret_cast<uint64_t>(&(variable)); }, ::nue::legacy::ps4::Status::Done, "", false }

// The table is kept, not copied. A second table for the same library adds to the first; the last one added wins.
void add_library(const char* library, const char* module, const Export* exports, size_t count);

const Export* find_export(std::string_view library, std::string_view nid);
bool has_module(std::string_view module);                               // with or without .prx or .sprx: whether the layer stands for that file

// One function replaced by the host program, by its real name: `address` from host<>() or of a recompiled function. Before the images are linked.
void override_import(const char* library, const char* name, uint64_t address);
uint64_t overridden(std::string_view library, std::string_view nid);    // that address; 0: it is not replaced. It wins over the title's own modules too

// The address an import gets: override, table, or a stub that stops (for data: 256 bytes of zeros).
uint64_t resolve_import(std::string_view library, std::string_view nid, bool function = true);

// Real names for the messages, if the project has a list of them. Null, or a null answer: the NID is shown.
void set_nid_names(const char* (*lookup)(const char* nid));

void for_each_export(void (*visit)(void* user, const char* library, const Export& e), void* user);       // for the documentation and its tools

}  // namespace nue::legacy::ps4
