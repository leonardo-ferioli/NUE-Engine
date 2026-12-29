// Running an SPU program: recompiled code where there is some for what lies in the local store, the interpreter everywhere else.
//
// Programs load, overlay and patch their own code, so an address alone does not say which translation is right. A recompiled image is registered with the bytes it
// was made from; run() uses it while the local store holds these bytes at its place, and looks again when ctx.image_changed moves (code_written()). What it does in which case,
// and what it costs, is in src/legacy/cell_spu/README.md.
#pragma once
#include "nue_legacy/cell_spu/host.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::cell_spu {

struct SPUFuncMapping { uint32_t address; SPUFunc* host; };        // sorted by address; an offset in the image when it is relocatable. Every place that can be entered is here,
                                                                   // and what is not is interpreted. `host` null: a place that nobody translated

inline constexpr uint32_t kSpuCodeVersion = 1;
struct SPUImage {                       // what nue_spu_recomp writes: `extern const cell_spu::SPUImage <name>_image;`
    uint32_t version;                   // kSpuCodeVersion
    const char* name;
    bool relocatable;                   // finds its load address itself: runs anywhere, ctx.base says where
    uint32_t address, size;             // of its code in the local store, without data that the program writes to. A relocatable one has no address: 0
    uint64_t hash;                      // of those bytes: code_hash()
    const uint8_t* bytes;               // the same bytes, to compare; null: only the hash is compared, for a port that must not carry the console's code with it
    const SPUFuncMapping* functions;
    uint32_t function_count;
    uint64_t start = 0;                 // code_hash() of its first 16 bytes; 0: not said. Without `bytes` a relocatable image is found quickly by it, and slowly without it
};

uint64_t code_hash(std::span<const uint8_t> code);                 // XXH3, 64 bits, seed 0: the same on every processor

// Process-wide, and safe from any thread. An image stays registered while the program runs, and has to exist that long with all it points to. One that contradicts itself (another
// version, a function outside of its code, a hash that is not that of its bytes) is refused with a line in the log.
void add_image(const SPUImage& image);
// The image whose code is in this local store at `pc`, and where it lies: its base when it is relocatable, else 0. null: none. A relocatable image is found where it lies on
// a quadword. When several are there, those with a fixed address come first; among these, and among the relocatable ones, one that has a function at `pc`.
const SPUImage* find_image(const uint8_t* ls, uint32_t pc, uint32_t* base);

// Runs from ctx.pc until ctx.leave is something else than kStay or kReload, and returns it. ctx.leave stays as it is: who goes on with a program that has stopped sets it to kStay.
// ctx.image and ctx.base are run()'s own; it looks for the image anew each time it is called. The thread's floating point is as an SPU wants it meanwhile, also in the host's calls.
SPULeave run(SPUContext& ctx);
// The interpreter alone, for at most `steps` instructions or until pc is a place that `image` has a function for.
SPULeave interpret(SPUContext& ctx, uint64_t steps, const SPUImage* image = nullptr);
void set_interpreter_only(bool on);     // for tests: the same program both ways. Counts for programs that run already, too

// Something wrote to [address, address + bytes) of the local store that may be code: a DMA transfer, another processor. The guest's own `sync` calls it too, for all of it.
// What does not touch the image that is running is no news to it, and does not count: recompiled code returns to run() whenever this counts, and most transfers bring data.
// A thread that is not the one that runs `ctx` cannot know which image that is: it says (ctx, 0, kLocalStore).
inline void code_written(SPUContext& ctx, uint32_t address, uint32_t bytes) {
    if (bytes < kLocalStore && ctx.image) {
        const uint32_t start = ctx.image->relocatable ? ctx.base : ctx.image->address;
        if (((start - address) & kAddressMask) >= bytes && ((address - start) & kAddressMask) >= ctx.image->size) return;       // both go round at the end
    }
    __atomic_fetch_add(&ctx.image_changed, 1u, __ATOMIC_RELEASE);
}

// The state of a program that starts at `entry`: everything zero, also ctx.user, and the stack at the top of the local store (0x3FFF0 in $1). The local store stays as it is.
void reset(SPUContext& ctx, uint8_t* ls, SPUHost& host, uint32_t entry);
// The host's floating point set as an SPU wants it (cut off, no denormals, no exceptions) while the guard lives. run() and interpret() see to it themselves: this is for a host
// that calls recompiled functions or the fast forms of ops.h by itself, or runs many short programs.
class FloatMode {
public:
    FloatMode();
    ~FloatMode();
    FloatMode(const FloatMode&) = delete;
    FloatMode& operator=(const FloatMode&) = delete;
private:
    uint32_t saved_;
};

// What run() had to interpret, for a port that wants to know which images it has not recompiled: a piece of code as it lay in the local store, code_hash() of it, and how many
// instructions of it ran. `address` is where it lay, so of a relocatable image it says nothing. The one with the most instructions comes first.
struct Missed { uint32_t address; uint32_t bytes; uint64_t hash; uint64_t instructions; };
std::vector<Missed> missed();

// ---- the program file inside a game: ELF32, big-endian, machine 23. Read from its program headers only.
struct SPUSegment { uint32_t type; uint32_t address, size; uint32_t offset; uint32_t fill; };      // 1 copy `size` bytes from `offset` of the file, 2 fill with `fill`, 4 information
struct SPUElf { uint32_t entry = 0; std::vector<SPUSegment> segments; char name[33] = {}; };
// False, and `elf` is empty: this is no SPU program, or a damaged one. Segments come in the order of the file, and may lie over one another (overlays): the later one wins.
bool read_elf(std::span<const uint8_t> file, SPUElf& elf);
size_t elf_size(std::span<const uint8_t> from_header);         // of an SPU program that starts here, with its sections if it has them; 0: none does. For searching a PPU image

}  // namespace nue::legacy::cell_spu
