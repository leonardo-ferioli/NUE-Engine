// The files of a Switch title's code: NSO and NRO modules, main.npdm. Everything here is numbers and bytes: no memory of the guest, no bridge.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <array>
#include <functional>
#include <optional>
#include <string_view>

namespace nue::legacy::nx {

enum class RelocationKind : uint32_t { Relative, Absolute, GlobData, JumpSlot };
struct Relocation { uint64_t offset = 0; RelocationKind kind = RelocationKind::Relative; uint32_t symbol = 0; int64_t addend = 0; };
struct Symbol {
    std::string name;
    uint64_t value = 0, size = 0;               // value: from the start of the image
    bool defined = false, function = false, weak = false;
};
struct Section { uint32_t offset = 0, bytes = 0; };                                         // in the image

struct Module {
    std::string name;                           // "main", "sdk", "subsdk0"; of an NRO, what the caller says
    bool nro = false, bits32 = false;
    std::array<uint8_t, 32> build_id{};
    std::string sdk_version;                    // from .api_info, when it is there
    std::vector<uint8_t> image;                 // text, rodata and data at their places, decompressed
    uint64_t memory_bytes = 0;                  // with .bss, up to a page
    Section text, rodata, data, bss;
    uint64_t eh_frame_header = arm::kNowhere, module_object = arm::kNowhere, dynamic = arm::kNowhere;
    std::vector<Symbol> symbols;                // 0 is the empty one
    std::vector<Relocation> relocations;
    std::vector<uint64_t> init_array, fini_array;                                           // offsets of functions
    uint64_t init = arm::kNowhere, fini = arm::kNowhere;
    const Symbol* find(std::string_view symbol) const;                                      // a defined one
};
// `error` names what is wrong: damaged, compressed with ZBIC (Switch 2), a relocation that nobody knows. Whatever the bytes are, nothing is read outside them.
std::optional<Module> read_nso(std::span<const uint8_t> file, const std::string& name, std::string* error);
std::optional<Module> read_nro(std::span<const uint8_t> file, const std::string& name, std::string* error);

struct ProcessInfo {                            // main.npdm
    std::string name, product_code;
    bool bits64 = true;
    uint32_t address_space = 3;                 // 0 32 bits, 1 36, 2 32 without alias region, 3 39
    uint8_t priority = 44, core = 0;
    uint32_t stack_bytes = 0x100000, version = 0, system_resource_bytes = 0;
    uint64_t program_id = 0;
    std::vector<std::string> services;
};
std::optional<ProcessInfo> read_npdm(std::span<const uint8_t> file, std::string* error);

// Writes the module into memory that holds memory_bytes, applies the relocations and gives the image its address. `resolve` answers for every symbol that a relocation
// names, also for those that the module defines itself: its address, or 0. So a host function can take the place of a module's own one (Host::link), as the vtable of the
// SDK's film decoder needs.
void place(const Module& module, uint8_t* memory, uint64_t address, const std::function<uint64_t(const Symbol&)>& resolve);

arm::Program to_program(const Module& module, const std::string& prefix = "");              // named <prefix><name>, relocatable, with symbols, imports and the unwind index

}  // namespace nue::legacy::nx
