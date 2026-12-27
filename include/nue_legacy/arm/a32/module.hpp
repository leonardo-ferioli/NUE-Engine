// What the recompiler writes about a 32-bit program, `extern const A32Module <name>_module;`, and the table that finds the function of an address.
#pragma once
#include "nue_legacy/arm/a32/context.h"
#include "nue_legacy/arm/program.hpp"

#include <span>
#include <string>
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
    const A32Extent* extents;           // one for each entry, in the same order (those of one function are equal); null when the option `extents` is off
    // A relocatable program (CRO): keys, extents and the generated code count from the start of the image, and the code adds this. The bridge writes it when the
    // module has its place, before attach(). Null: the addresses are final.
    uint32_t* load_base;
};

// The functions of one processor: a hash table over the rows of every module. Changing it is not for two threads at once, nor for one while another runs guest code of the
// same processor; whoever changes it calls a32_forget() for the contexts that use it.
class A32Code {
public:
    void attach(const A32Module& module);                       // a later one is asked before an earlier one
    void detach(const A32Module& module);
    void set(uint32_t key, A32Function function);               // a host function at an address, or in place of a guest one. Null takes it away
    A32Function find(uint32_t key) const;                       // null: none
    struct Candidate { const A32Module* module; uint32_t index; };
    std::vector<Candidate> candidates(uint32_t key) const;      // every module that has this key, in the order in which they are asked: overlays that share the address
    std::span<const A32Module* const> modules() const { return modules_; }

    // ---- code that takes another's place in memory: overlays, routines that the program copies to fast memory
    // Copies guest memory as the processor sees it now. False: not all of it is plain memory. a32_read_pages and a32_read_flat (run.hpp) do that for the two models.
    using Read = bool (*)(const void* from, uint32_t address, void* out, uint32_t bytes);
    // From now on a row of a module that has extents answers only while the bytes that its function was made from are in memory. When those of several modules are, the
    // module wins of whose functions the most are there: two overlays often have the same function at the same address, and each calls its own neighbours by name. What
    // was compared is not compared again until forget(). Modules without extents answer always, and so do relocatable ones: the loader changes words of their code.
    // find() writes down what it found: with a comparison it is for one thread at a time.
    void compare(Read read, const void* from);
    // The guest, a DMA channel or a card wrote there. True: a function that find() gave may not be there any more, so a32_forget() is due (a32_wrote_code does both).
    bool forget(uint32_t address, uint32_t bytes);
    bool present(const Candidate& candidate) const;             // its bytes are in memory now. Without a comparison, always

    // ---- what is where, for whoever has an address and no key
    struct Place { const A32Module* module = nullptr; uint32_t key = 0; A32Function function = nullptr; };
    Place at(uint32_t address) const;                           // the last row at or before an address: the function that it lies in, as far as rows tell
    bool landing(uint32_t key) const;                           // the row that find() answers with is in the middle of a function
    std::string describe(uint32_t address) const;               // "08000234 (rom, 0x34 behind 08000200)"

private:
    struct Link { uint32_t module, row; };                      // the next one that has the same key. Below kHost, `module` counts in loaded_
    enum : uint32_t { kFree = ~0u, kNone = ~0u - 1, kHost = ~0u - 2 };
    struct Slot { uint32_t key; Link first; };
    struct Host { A32Function function; Link next; };
    struct Span { uint32_t address, size, crc; uint64_t checked; };                                // checked: twice the number of the change after which it was compared, + 1 if it was there
    struct Loaded {
        const A32Module* module = nullptr;                      // null: free
        uint32_t base = 0;                                      // of a relocatable one, as it was when it was attached
        uint32_t low = 0, high = 0;                             // the addresses of its code: from the first to behind the last, which is a guess without extents
        std::vector<Link> next;                                 // by row
        std::vector<uint32_t> span;                             // by row: which of `spans`. Empty: this module is not compared
        std::vector<Span> spans;                                // one for each function, however many rows it has
        std::vector<uint64_t> written;                          // by block of kBlock bytes from `low` on: the last change of it
        uint64_t changed = 0, counted = 0;                      // the last change of any block; the one after which `there` was counted, + 1
        uint32_t there = 0;                                     // how many of `spans` are in memory
        bool answered = false;                                  // find() gave a function of it since the last change
    };
    static constexpr uint32_t kBlockShift = 8;

    const Slot* slot(uint32_t key) const;
    Slot& make_slot(uint32_t key);
    void make_room(size_t more);
    void prepare(Loaded& l);
    Link pick(uint32_t key) const;
    Link choose(Link first) const;
    bool there(Loaded& l, uint32_t span) const;
    uint32_t count(Loaded& l) const;
    A32Function function(Link link) const;

    std::vector<const A32Module*> modules_;
    std::vector<Slot> slots_;                                   // a power of two, at most half full
    size_t used_ = 0;                                           // those that have or had a key
    uint32_t shift_ = 0;                                        // of the hash, down to an index
    std::vector<Host> hosts_;
    std::vector<uint32_t> free_hosts_;
    mutable std::vector<Loaded> loaded_;
    uint64_t change_ = 1;
    Read read_ = nullptr;
    const void* from_ = nullptr;
};

}  // namespace nue::legacy::arm
