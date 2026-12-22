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
    // for the renaming (plan_renames)
    bool blit = false, blit_full = false;   // a blit (a StretchRect of the same size): blit_full when it copies the whole texture
    bool clear_color = false;        // the view starts with a colour clear
    uint32_t draws = 0;
    uint16_t copy_source = none;     // the view's first draw copies this texture onto its target texel for texel (DrawDesc::copy_source)
    std::vector<uint16_t> samples;   // the textures its draws sample
    bool samples_any(uint16_t t) const { for (uint16_t s : samples) if (s == t) return true; return false; }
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

// 3. Renaming a copy that goes there and back (the game's glows: copy A to B, draw on B, StretchRect B back to A): the draws can go to A directly.
//    View X's only draw copies A onto B exactly (DrawDesc::copy_source) and is the frame's first use of B; the views until a blit of B onto A (whole
//    texture, same size) draw on B without clearing it and without reading or writing A or B otherwise; after the blit nothing in the frame reads B
//    before overwriting it. Then X draws into a 1x1 scratch target instead, the views in between draw on A, and the blit is dropped: A ends the same
//    and B is not read again. B must then also be overwritten before any read in the next frame: the plan is used only after `frames_needed` frames
//    in a row that began B with such a copy AND had the same structure around it (the signature: the views from X to the blit, and every view of
//    the frame that touches A or B, in order); a frame with another structure (a pause, a menu over the scene) keeps its copy. The one exposure
//    left: the first frame after a renamed one reads B before writing it (its structure changed): that frame shows the stale B, is counted
//    (`failures`, BgfxStats::rename_failures) and logged, and B is never renamed again.
struct RenamePlan {
    std::vector<size_t> silenced, dropped;              // view indices
    std::vector<std::pair<size_t, uint16_t>> retarget;   // view index, its new colour target
    uint32_t renamed = 0;
    bool read_after_rename = false;
    uint32_t failures = 0;                               // textures read before being written in this frame after renamed frames
};
class RenameHistory {
public:
    struct Entry { uint32_t frames = 0; uint64_t signature = 0; bool banned = false; };
    void forget(uint16_t t) { entries_.erase(t); }
    void clear() { entries_.clear(); }
    Entry& at(uint16_t t) { return entries_[t]; }
    template <class F> void each(F f) { for (auto& [t, e] : entries_) f(t, e); }
private:
    std::unordered_map<uint16_t, Entry> entries_;
};

// Applies the renames to `v` too (the views drawing on A then target A; X no longer counts as a pass), so that plan_frame sees the frame as drawn.
inline RenamePlan plan_renames(std::vector<ViewUse>& v, RenameHistory& history, uint32_t frames_needed) {
    RenamePlan plan;
    const size_t n = v.size();
    auto touches = [&](size_t k, uint16_t t) { return (v[k].pass && v[k].color == t) || v[k].samples_any(t) || (!v[k].pass && (v[k].color == t || v[k].source == t)); };
    // what the frame does first with each texture a run of the plan used: a read after a renamed frame breaks the plan for it
    history.each([&](uint16_t t, RenameHistory::Entry& e) {
        for (size_t k = 0; k < n; ++k) {
            if (!touches(k, t)) continue;
            const bool overwrites = v[k].pass && v[k].color == t && !v[k].samples_any(t) && (v[k].clear_color || (v[k].copy_source != ViewUse::none && v[k].draws >= 1));
            if (!overwrites) { if (e.frames > frames_needed && !e.banned) { e.banned = true; plan.read_after_rename = true; ++plan.failures; } e.frames = 0; }
            break;
        }
    });
    for (size_t x = 0; x < n; ++x) {
        // the copy's view goes to the scratch target: a depth buffer bound to it is fine as long as it does not use or clear it
        if (!v[x].pass || v[x].draws != 1 || v[x].copy_source == ViewUse::none || v[x].layer || v[x].mip) continue;
        if (v[x].depth != ViewUse::none && (v[x].draws_use_depth || v[x].clear_depth || v[x].clear_stencil)) continue;
        const uint16_t a = v[x].copy_source, b = v[x].color;
        if (a == b) continue;
        bool first = true;
        for (size_t k = 0; k < x && first; ++k) if (touches(k, b)) first = false;
        if (!first) continue;
        size_t j = n;
        std::vector<size_t> between;
        bool ok = true;
        for (size_t k = x + 1; k < n && ok && j == n; ++k) {
            if (!v[k].pass && v[k].blit && v[k].blit_full && v[k].source == b && v[k].color == a) { j = k; break; }
            if (v[k].samples_any(a) || v[k].samples_any(b) || (!v[k].pass && (touches(k, a) || touches(k, b))) || (v[k].pass && v[k].color == a)) ok = false;
            else if (v[k].pass && v[k].color == b) { if (v[k].clear_color || v[k].layer || v[k].mip) ok = false; else between.push_back(k); }
        }
        if (!ok || j == n) continue;
        for (size_t k = j + 1; k < n && ok; ++k) {
            if (!touches(k, b)) continue;
            const bool overwrites = v[k].pass && v[k].color == b && !v[k].samples_any(b) && (v[k].clear_color || v[k].copy_source != ViewUse::none);
            if (!overwrites) ok = false;
            break;
        }
        if (!ok) continue;
        // the structure around the pattern: views X .. blit, and every view touching A or B
        uint64_t sig = 0xcbf29ce484222325ull;
        auto mix = [&](uint64_t value) { sig = (sig ^ value) * 0x100000001b3ull; sig ^= sig >> 29; };
        auto mix_view = [&](size_t k) { mix(uint64_t(v[k].pass) | uint64_t(v[k].blit) << 1 | uint64_t(v[k].color) << 8 | uint64_t(v[k].source) << 24 | uint64_t(v[k].depth != ViewUse::none) << 40 | uint64_t(v[k].copy_source != ViewUse::none) << 41); };
        for (size_t k = x; k <= j; ++k) mix_view(k);
        mix(0xFEEDu);
        for (size_t k = 0; k < n; ++k) if (touches(k, a) || touches(k, b)) mix_view(k);
        RenameHistory::Entry& e = history.at(b);
        if (e.signature != sig) { e.signature = sig; e.frames = 0; }
        const bool use = e.frames >= frames_needed && !e.banned;
        ++e.frames;
        if (!use) continue;
        plan.silenced.push_back(x);
        plan.dropped.push_back(j);
        for (size_t k : between) { plan.retarget.emplace_back(k, a); v[k].color = a; }
        v[x].pass = false;   // its draw goes to the scratch target
        v[j].blit = false; v[j].color = ViewUse::none; v[j].source = ViewUse::none;
        ++plan.renamed;
    }
    return plan;
}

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
