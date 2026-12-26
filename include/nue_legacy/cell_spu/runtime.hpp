// Running an SPU program: recompiled code where there is some for what lies in the local store, the interpreter everywhere else.
//
// Programs load, overlay and patch their own code, so an address alone does not say which translation is right. A recompiled image is registered with the bytes it
// was made from; run() uses it while the local store holds these bytes at its place, and looks again when ctx.image_changed moves (code_written()).
#pragma once
#include "nue_legacy/cell_spu/host.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::cell_spu {

struct SPUFuncMapping { uint32_t address; SPUFunc* host; };        // sorted by address; an offset in the image when it is relocatable. Every place that can be entered is here

inline constexpr uint32_t kSpuCodeVersion = 1;
struct SPUImage {                       // what nue_spu_recomp writes: `extern const cell_spu::SPUImage <name>_image;`
    uint32_t version;                   // kSpuCodeVersion
    const char* name;
    bool relocatable;                   // finds its load address itself: runs anywhere, ctx.base says where
    uint32_t address, size;             // of its code in the local store
    uint64_t hash;                      // of those bytes: code_hash()
    const uint8_t* bytes;               // the same bytes, to compare; null: only the hash is compared
    const SPUFuncMapping* functions;
    uint32_t function_count;
};

uint64_t code_hash(std::span<const uint8_t> code);

// Process-wide, and safe from any thread. An image stays registered while the program runs.
void add_image(const SPUImage& image);
// The image whose code is in this local store at `pc`; its base when it is relocatable. null: none.
const SPUImage* find_image(const uint8_t* ls, uint32_t pc, uint32_t* base);

// Runs from ctx.pc until ctx.leave is something else than kStay or kReload, and returns it.
SPULeave run(SPUContext& ctx);
// The interpreter alone, for at most `steps` instructions or until pc is a place that `image` has a function for.
SPULeave interpret(SPUContext& ctx, uint64_t steps, const SPUImage* image = nullptr);
void set_interpreter_only(bool on);     // for tests: the same program both ways

// Something wrote to [address, address + bytes) of the local store that may be code: a DMA transfer, another processor. The guest's own `sync` calls it too.
inline void code_written(SPUContext& ctx, uint32_t /*address*/, uint32_t /*bytes*/) { ++ctx.image_changed; }

// The state of a program that starts at `entry` with everything zero, the stack at the top of the local store, and the host's floating point set as an SPU wants
// it (cut off, no denormals) while the guard lives.
void reset(SPUContext& ctx, uint8_t* ls, SPUHost& host, uint32_t entry);
class FloatMode {
public:
    FloatMode();
    ~FloatMode();
    FloatMode(const FloatMode&) = delete;
private:
    uint32_t saved_;
};

// What ran without a translation, for a port that wants to know which images it has not recompiled.
struct Missed { uint32_t address; uint32_t bytes; uint64_t hash; uint64_t instructions; };
std::vector<Missed> missed();

// ---- the program file inside a game: ELF32, big-endian, machine 23. Read from its program headers only.
struct SPUSegment { uint32_t type; uint32_t address, size; uint32_t offset; uint32_t fill; };      // 1 copy `size` bytes from `offset` of the file, 2 fill with `fill`, 4 information
struct SPUElf { uint32_t entry = 0; std::vector<SPUSegment> segments; char name[33] = {}; };
bool read_elf(std::span<const uint8_t> file, SPUElf& elf);
size_t elf_size(std::span<const uint8_t> from_header);         // of an SPU program that starts here, 0: none does. For searching a PPU image

}  // namespace nue::legacy::cell_spu
