// What the recompiler writes about a 32-bit program, `extern const A32Module <name>_module;`, and the table that finds the function of an address.
#pragma once
#include "nue_legacy/arm/a32/context.h"
#include "nue_legacy/arm/program.hpp"

#include <span>
#include <unordered_map>
#include <vector>

namespace nue::legacy::arm {

inline constexpr uint32_t kA32CodeVersion = 1;          // grows when code of an older recompiler no longer fits these headers

struct A32Entry { uint32_t key; A32Function function; };                    // sorted by key. Places in the middle of a function that the guest can come back to are here too
struct A32Extent { uint32_t address, size, crc; };                          // the bytes that a function was made from, its literals included (crc32, zlib's)

struct A32Module {
    uint32_t version;                   // kA32CodeVersion
    const char* name;                   // Program::name
    Isa isa;
    uint32_t processor;                 // Program::processor
    int32_t overlay;                    // Program::overlay
    uint64_t code_hash;                 // code_hash() of the program: the bridge compares it with what it loaded
    const A32Entry* entries;
    uint32_t entry_count;
    const A32Extent* extents;           // one for each entry, in the same order; null when the option `extents` is off
    // A relocatable program (CRO): keys, extents and the generated code count from the start of the image, and the code adds this. The bridge writes it when the
    // module has its place, before attach(). Null: the addresses are final.
    uint32_t* load_base;
};

// The functions of one processor. Changing it is not for two threads at once, nor for one while another runs guest code of the same processor; whoever changes it
// calls a32_forget() for the contexts that use it.
class A32Code {
public:
    void attach(const A32Module& module);                       // a later one is asked before an earlier one
    void detach(const A32Module& module);
    void set(uint32_t key, A32Function function);               // a host function at an address, or in place of a guest one. Null takes it away
    A32Function find(uint32_t key) const;                       // null: none
    struct Candidate { const A32Module* module; uint32_t index; };
    std::vector<Candidate> candidates(uint32_t key) const;      // every module that has this key: overlays that share the address
    std::span<const A32Module* const> modules() const { return modules_; }

private:
    std::vector<const A32Module*> modules_;
    std::unordered_map<uint32_t, A32Function> set_;
};

}  // namespace nue::legacy::arm
