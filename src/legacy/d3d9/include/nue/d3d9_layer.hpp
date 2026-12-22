// nue_d3d9: the Direct3D 9 layer. It implements d3d9::Device (what a Direct3D 9 game says, handle-based, no COM and no guest pointers) on top of
// a gpu::Gpu (what a modern API does). All Direct3D 9 semantics live here: state shadow and state blocks, resource lifetime and locks, format
// conversion, vertex declarations, shader translation and the fixed-function pipeline, pass (render target) management, buffer policy.
#pragma once
#include "nue/d3d9_device.hpp"
#include "nue/gpu.hpp"
#include <memory>
#include <string>

namespace nue::d3d9 {

// Ready GPU data by content (ASTC 4x4 blocks prepared ahead for the game's textures; the host's packages): see LayerOptions::ready_texture_hook.
struct ReadyLevel { const void* data = nullptr; uint32_t bytes = 0; };
struct ReadyTextureQuery {
    uint32_t d3d_format = 0, width = 0, height = 0, levels = 0;   // the game's texture: DXT1 / DXT3 / DXT5 or A8R8G8B8; width / height of level 0
    const uint32_t* level_crc32 = nullptr;     // per level (largest first): CRC-32 (IEEE, zlib's) of the level's bytes
    const void* const* level_bytes = nullptr;  // per level: the bytes as the game wrote them (its own layout: rows of blocks / pixels, no padding)
    const uint32_t* level_size = nullptr;      // per level: their size (DXT: blocks across x block bytes x blocks down, at least one block; A8R8G8B8: w * h * 4)
};
// Fills out[0 .. levels-1] with each level's ASTC 4x4 UNORM blocks (16 bytes a block, rows of blocks without padding) and returns true when every
// level is found; false: the texture is made as without the hook. The pointers must stay valid as long as the layer lives (a mapped store does).
// Called on the layer's thread (the worker in worker mode), at most once per texture; it must not block.
using ReadyTextureHook = bool (*)(void* user, const ReadyTextureQuery& query, ReadyLevel* out);

struct LayerOptions {
    // Dynamic buffer policy: a buffer that is rewritten after it was drawn from is served through transient copies of the ranges draws read.
    bool log_unsupported = true;
    // Keep a CPU copy of texture contents after upload (needed for lock-and-modify patterns on managed textures); costs memory.
    bool keep_texture_copies = false;
    // Dump the first N translated shader pairs' failures to the log callback.
    void (*log)(const char* message) = nullptr;
    // Debugging: only draws numbered first..last (counted over the whole replay) are executed.
    uint64_t debug_draw_first = 0, debug_draw_last = ~0ull, debug_draw_also = ~0ull;   // also execute this one draw
    bool debug_record_draws = false;
    uint32_t msaa_override = 0;        // 0 = as the game asks; 1 = no multisampling; 2, 4, 8, 16 = that many samples for every multisampled target
    bool profile = false;              // time the phases of every draw (Layer::profile_report)
    // Texture contents are kept in system memory after the upload (what a later Lock reads back, like the managed pool of the real runtime) up to this many MB;
    // system-memory textures always keep theirs. 0 = never keep copies of textures that live on the GPU.
    uint32_t texture_copy_mb = 160;
    bool mark_missing_textures = false;   // a texture that is sampled without any data is drawn as a magenta checker (see Layer::set_mark_missing_textures)
    // A text file listing the shader programs made in earlier runs (pairs of game shaders and the options they were translated with). When both shaders
    // of a listed program exist, the program is made at once (the game creates its shaders while loading) instead of at its first draw, which may be in
    // the middle of a race; programs made at a draw are added to the file. Empty = no list.
    std::string program_list;
    // Fewer loads and stores on a tiled GPU (docs/D3D9_BGFX.md "Passes on a tiled GPU"); the pictures are the same. On by default; the environment
    // variables NUE_NO_DEFERRED_CLEAR / NUE_NO_LOAD_SKIP / NUE_NO_STENCIL_CLEAR=1 also turn them off (to compare).
    bool defer_clears = true;          // a clear-only pass of the back buffer or a render target surface becomes the clear of the next pass on it
    bool skip_color_loads = true;      // a pass whose first draw fills the target starts with a clear instead of loading the target
    bool clear_unused_stencil = true;  // a depth-only clear also clears a stencil whose contents cannot matter
    // Textures by content: with a hook and a GPU that takes ASTC 4x4, a DXT texture the GPU cannot sample as DXT (a phone without BC) and, with
    // ready_argb8, an A8R8G8B8 one, is made on the GPU only once the game has filled it (or at its first use): from the hook's ASTC levels on a hit,
    // else as before (DXT decoded to RGBA8). A later write to an ASTC texture makes it RGBA8 again from the game's data (LayerStats::ready_demoted).
    ReadyTextureHook ready_texture_hook = nullptr;
    void* ready_texture_user = nullptr;
    bool ready_textures = true;        // use the hook when there is one
    bool ready_argb8 = true;           // A8R8G8B8 textures too (4x smaller as ASTC); X8R8G8B8 never (the store does not key it)
    bool debug_log_passes = false;     // log every pass and copy as it is opened   // keep a description of the last draws (Layer::recent_draws)
};

// What the layer did, for tests, the replay tool and the performance work.
struct LayerStats {
    uint64_t draws = 0, draws_fixed_function = 0, draws_skipped = 0, draw_up = 0, passes = 0, clears = 0, partial_clears = 0, frames = 0;
    uint64_t static_buffer_uploads = 0, static_buffer_bytes = 0, transient_copies = 0, transient_bytes = 0, transient_dedupe_hits = 0, index_rewrites = 0, fan_conversions = 0;
    uint64_t texture_uploads = 0, texture_upload_bytes = 0, texture_converted_bytes = 0;
    uint64_t programs = 0, shader_translations = 0, shader_failures = 0, constants_bytes = 0;
    double program_ms = 0;   // time spent making new programs (shader translation + the adapter's program creation), accumulated
    uint64_t programs_ahead = 0;   // programs made ahead from LayerOptions::program_list (included in programs and program_ms)
    uint64_t texture_create_failures = 0, buffer_create_failures = 0, sampled_before_upload = 0, textures_created = 0;
    uint64_t relocks_with_data = 0, relocks_without_discard = 0, texture_updates_after_use = 0, rt_sampled_stale = 0, missing_texture_draws = 0, texture_copy_bytes = 0, texture_update_calls = 0;
    uint64_t stretch_rects = 0, unsupported_calls = 0, bad_handles = 0;
    uint64_t state_block_applies = 0, state_block_program_changes = 0;   // StateBlock::Apply calls, and those that changed what selects the program
    uint64_t ready_textures = 0, ready_missed = 0, ready_demoted = 0, ready_levels = 0, ready_bytes = 0;   // textures made from the hook's ASTC levels, made as before after a miss, made RGBA8 again after a write; their levels and bytes
    uint64_t stencil_clears_added = 0;   // depth clears that clear the stencil too (it cannot matter): a tiled GPU then loads nothing
    uint64_t color_loads_skipped = 0;   // passes whose first draw fills the target: started with a clear instead of loading the target
    uint64_t clears_deferred = 0, clears_folded = 0;   // clear-only passes held back, and those the next pass on the same targets took (no store + load)
    uint64_t verify_mismatches = 0;          // NUE_VERIFY_DRAW_CACHE=1: draws whose cached program or constants differ from a fresh selection (must stay 0)
    uint64_t gpu_resets = 0, levels_restored = 0, levels_lost = 0;   // gpu_objects_lost: calls, texture levels uploaded again from their kept copy, levels that had none
    uint64_t draw_by_primitive[8] = {};
};

class Layer : public Device {
public:
    virtual const LayerStats& stats() const = 0;
    virtual void flush() = 0;                 // closes the open pass so that everything drawn so far is submitted to the Gpu
    // The Gpu lost every object it had made (Gpu::device_reset was called: the engine re-created its device). The layer drops its Gpu ids and makes
    // its objects again: textures from their kept copies (LayerOptions::texture_copy_mb; levels without a copy come back empty, render targets empty),
    // buffers from their shadows at their next draw, programs at their next draw, the back buffer and depth surfaces empty. Direct3D 9 state is unchanged.
    virtual void gpu_objects_lost() = 0;
    virtual std::string report() const = 0;
    virtual std::string audit() const = 0;
    // Debug aids for the live game: ask for a report of every texture the draws of the NEXT frame use (take_texture_report() returns it once it is ready, then empty),
    // and draw textures that have no data as a magenta checker so that they are visible.
    virtual void request_texture_report() = 0;
    virtual std::string take_texture_report() = 0;
    virtual void set_mark_missing_textures(bool on) = 0;
    virtual bool mark_missing_textures() const = 0;    // textures alive by format and size, uploaded or not, sampled before any data, creation failures
    virtual void reset_profile() = 0;
    virtual std::string profile_report() const = 0;   // where the time of the draws went (needs LayerOptions::profile)
    virtual std::string recent_draws() const = 0;   // the last draws described (needs LayerOptions::debug_record_draws)   // human-readable summary of unsupported features met so far
};

std::unique_ptr<Layer> create_layer(gpu::Gpu& gpu, const LayerOptions& options = {});

}  // namespace nue::d3d9
