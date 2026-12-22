// What the bgfx adapter changes in a recorded frame before it is submitted, so that a tiled GPU (a phone's Mali, Adreno, Apple) loads and stores
// less: every view of a frame is known at Present, and a view's frame buffer and clear flags may still be changed then. The picture stays the same.
//
// 0. Depth nobody uses. A view whose draws neither test, write nor stencil and that does not clear its depth buffer gets none: its pass then
//    neither loads nor stores it (the game's HUD over the scene keeps the scene's depth bound and loaded it at full resolution for nothing).
// 1. Depth for depth-less views. A view without a depth buffer between views that draw into the same colour target with one depth buffer gets that
//    depth attached: its draws do not test, write or stencil (the layer turns those off without a depth buffer), so they cannot change it, and the
//    run of views on that target becomes one render pass (bgfx's Vulkan backend ends a pass when the frame buffer changes: each end stores the
//    colour and the depth, each start loads them).
// 2. Discarding depth (BGFX_CLEAR_DISCARD_DEPTH | DISCARD_STENCIL: the Vulkan backend does not store the depth at the end of the pass; the other
//    backends ignore it). bgfx applies it at the end of the run of views on one frame buffer, so it is put on the run's last view, and only when
//    what the depth holds then is never read: the next view that really uses that depth in the frame starts with a clear of it, or no later view
//    of the frame uses it and the game cleared it at its first use in each of the last `frames_needed` frames (never again for a depth buffer that
//    was loaded at the start of a frame after such a run: the frame before may have discarded it).
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace nue::gpu {

struct ViewUse {
    static constexpr uint16_t none = 0xFFFF;
    bool pass = false;               // a view of draws (false: a blit, a copy, a read-back: it ends a run)
    uint16_t color = none, layer = 0, mip = 0;   // bgfx texture handle index of colour attachment 0 (or the copy's destination)
    uint16_t depth = none;           // bgfx texture handle index of the depth buffer
    uint16_t source = none;          // a copy's source
    bool stencil_format = false;     // the depth buffer has a stencil part
    bool clear_depth = false, clear_stencil = false;
    bool draws_use_depth = false;    // a draw of the view tests or writes depth, or uses stencil
};

struct FramePlan {
    std::vector<uint16_t> depth;     // per view: the depth buffer it gets (ViewUse::none: none)
    std::vector<bool> discard;       // per view: add the discard flags to its clear
    uint32_t attached = 0, discarded = 0, detached = 0;
    bool loaded_after_discard = false;   // a depth buffer was loaded at the start of this frame after frames that let it be discarded (the picture may differ: logged)
};

class DepthHistory {
public:
    struct Entry { uint32_t clears = 0; bool loaded = false; };   // loaded: once loaded at the start of a frame that followed enough clears
    void forget(uint16_t depth) { entries_.erase(depth); }
    void clear() { entries_.clear(); }
    const Entry* find(uint16_t depth) const { auto it = entries_.find(depth); return it == entries_.end() ? nullptr : &it->second; }
    Entry& at(uint16_t depth) { return entries_[depth]; }
private:
    std::unordered_map<uint16_t, Entry> entries_;
};

inline FramePlan plan_frame(const std::vector<ViewUse>& v, DepthHistory& history, uint32_t frames_needed) {
    FramePlan plan;
    const size_t n = v.size();
    plan.depth.resize(n);
    plan.discard.assign(n, false);
    // a view that really uses its depth buffer: a draw tests, writes or stencils, or it clears it
    auto uses = [&](size_t k) { return v[k].pass && v[k].depth != ViewUse::none && (v[k].draws_use_depth || v[k].clear_depth || v[k].clear_stencil); };
    std::vector<uint16_t> depth(n);   // after step 0
    for (size_t i = 0; i < n; ++i) {
        depth[i] = v[i].depth;
        if (v[i].pass && v[i].depth != ViewUse::none && !uses(i)) { depth[i] = ViewUse::none; ++plan.detached; }
        plan.depth[i] = depth[i];
    }
    auto same_color = [&](size_t a, size_t b) { return v[a].pass && v[b].pass && v[a].color == v[b].color && v[a].layer == v[b].layer && v[a].mip == v[b].mip; };
    auto clears = [&](size_t i) { return v[i].clear_depth && (!v[i].stencil_format || v[i].clear_stencil); };

    // 1. runs of views on one colour target: one depth buffer, given to the views without one
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j + 1 < n && same_color(i, j + 1)) ++j;
        if (v[i].pass) {
            bool one = true, some_without = false, usable = true;
            uint16_t run_depth = ViewUse::none;
            for (size_t k = i; k <= j; ++k) {
                if (depth[k] == ViewUse::none) { some_without = true; if (v[k].draws_use_depth) usable = false; continue; }
                if (run_depth == ViewUse::none) run_depth = depth[k];
                else if (run_depth != depth[k]) one = false;
            }
            if (run_depth != ViewUse::none && one && some_without && usable)
                for (size_t k = i; k <= j; ++k) if (depth[k] == ViewUse::none) { if (v[k].depth == ViewUse::none) ++plan.attached; else --plan.detached; plan.depth[k] = run_depth; }
        }
        i = j + 1;
    }

    // 2. runs of views on one frame buffer (colour and depth after step 1): is the depth dead at the run's end?
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j + 1 < n && same_color(i, j + 1) && plan.depth[j + 1] == plan.depth[i]) ++j;
        const uint16_t run_depth = plan.depth[i];
        if (v[i].pass && run_depth != ViewUse::none) {
            // the next view that really uses it (the views given it in step 1 only carry it along), or a copy that reads it
            size_t next = n;
            for (size_t k = j + 1; k < n && next == n; ++k) if ((uses(k) && v[k].depth == run_depth) || (!v[k].pass && (v[k].source == run_depth || v[k].color == run_depth))) next = k;
            bool dead;
            if (next < n) dead = v[next].pass && clears(next);
            else { const DepthHistory::Entry* e = history.find(run_depth); dead = e && !e->loaded && e->clears >= frames_needed; }
            if (dead) { plan.discard[j] = true; ++plan.discarded; }
        }
        i = j + 1;
    }

    // the first real use of each depth buffer in this frame: a clear (the next frame will most likely clear it too) or a load
    std::vector<uint16_t> seen;
    for (size_t i = 0; i < n; ++i) {
        if (!uses(i)) continue;
        bool first = true;
        for (uint16_t s : seen) if (s == v[i].depth) first = false;
        if (!first) continue;
        seen.push_back(v[i].depth);
        DepthHistory::Entry& e = history.at(v[i].depth);
        if (clears(i)) ++e.clears;
        else { if (e.clears >= frames_needed && !e.loaded) { e.loaded = true; plan.loaded_after_discard = true; } e.clears = 0; }
    }
    return plan;
}

}  // namespace nue::gpu
