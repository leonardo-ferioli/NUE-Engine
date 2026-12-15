// Upscaling and frame generation (include/nue/upscale.h): provider registry, quality factors, render size, jitter sequence, input validation, handle lifetime.
// The GPU work belongs to the providers (internal/upscale_provider.h); the only one in the core is NONE.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

struct nue_upscale_s {
    nue_gfx gfx = nullptr;
    const nue_upscaler_ops* ops = nullptr;
    void* impl = nullptr;
    nue_upscale_desc desc;
    nue_upscaler_info info;
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    float last_dt = 0;
};

namespace {

struct Registry {
    std::mutex mutex;
    std::vector<const nue_upscaler_ops*> providers;
    std::set<nue_upscale> live;
    std::set<nue_gfx> watched;
};

void none_probe(nue_gfx, nue_upscaler_info* info) {
    info->caps = 0;
    info->renderers = 0xFFFFFFFFu;
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_TRUE;
}
nue_result none_create(nue_gfx, const nue_upscale_desc*, int32_t, int32_t, void** out) { *out = nullptr; return NUE_OK; }
nue_result none_configure(void*, const nue_upscale_desc*, int32_t, int32_t) { return NUE_OK; }
nue_result none_dispatch(void*, const nue_upscale_inputs*) { return NUE_OK_NOOP; }

const nue_upscaler_ops kNone = {sizeof(nue_upscaler_ops), NUE_UPSCALER_NONE, "None", none_probe, none_create, nullptr, none_configure, none_dispatch, nullptr, nullptr};

Registry& R() {
    static Registry* r = [] {
        auto* x = new Registry();
        x->providers.push_back(&kNone);
        uint32_t n = 0;
        const nue_upscaler_ops* const* builtin = nue_upscale_builtin_providers(&n);   // src/upscale: the providers that ship inside libnue
        for (uint32_t i = 0; builtin && i < n; ++i) x->providers.push_back(builtin[i]);
        return x;
    }();
    return *r;
}

// AUTO prefers the strongest provider first.
const nue_upscaler kAutoOrder[] = {NUE_UPSCALER_DLSS, NUE_UPSCALER_FSR4, NUE_UPSCALER_ANF, NUE_UPSCALER_XESS, NUE_UPSCALER_METALFX_TEMPORAL, NUE_UPSCALER_FSR3,
                                   NUE_UPSCALER_SGSR2, NUE_UPSCALER_ARM_ASR, NUE_UPSCALER_FSR2, NUE_UPSCALER_METALFX_SPATIAL, NUE_UPSCALER_SGSR1, NUE_UPSCALER_FSR1, NUE_UPSCALER_NIS, NUE_UPSCALER_LANCZOS, NUE_UPSCALER_BICUBIC, NUE_UPSCALER_BILINEAR, NUE_UPSCALER_NONE};

const uint32_t kProvidable = NUE_UPSCALE_CAP_NEEDS_DEPTH | NUE_UPSCALE_CAP_NEEDS_MOTION | NUE_UPSCALE_CAP_NEEDS_JITTER | NUE_UPSCALE_CAP_NEEDS_EXPOSURE;
const uint32_t kNeedsMask = kProvidable;

const nue_upscaler_ops* find_ops_locked(Registry& r, nue_upscaler id) {
    for (const nue_upscaler_ops* o : r.providers) if (o->id == id) return o;
    return nullptr;
}

void probe_ops(const nue_upscaler_ops* o, nue_gfx gfx, nue_upscaler_info* info) {
    std::memset(info, 0, sizeof(*info));
    info->struct_size = sizeof(*info);
    info->id = o->id;
    std::snprintf(info->name, sizeof(info->name), "%s", o->name ? o->name : "?");
    if (o->probe) o->probe(gfx, info);
    else std::snprintf(info->reason, sizeof(info->reason), "provider has no probe");
    if (!info->available && !info->reason[0]) std::snprintf(info->reason, sizeof(info->reason), "not available");
}

float scale_of(const nue_upscale_s& u, nue_upscale_quality q, float custom) {
    float s = (u.ops && u.ops->quality_scale) ? u.ops->quality_scale(q, custom) : nue_upscale_quality_scale(q, custom);
    return s >= 1.0f ? s : 1.0f;
}

void compute_render_size(nue_upscale_s& u) {
    if (!(u.info.caps & (NUE_UPSCALE_CAP_SPATIAL | NUE_UPSCALE_CAP_TEMPORAL)) || u.info.id == NUE_UPSCALER_CAS) {   // NONE and sharpen-only: no scaling
        u.render_w = u.desc.output_width; u.render_h = u.desc.output_height;
        return;
    }
    const float s = scale_of(u, u.desc.quality, u.desc.custom_scale);
    u.render_w = std::max(1, int(std::lround(double(u.desc.output_width) / s)));
    u.render_h = std::max(1, int(std::lround(double(u.desc.output_height) / s)));
}

float halton(uint32_t index, uint32_t base) {
    float f = 1.0f, r = 0.0f;
    while (index > 0) { f /= float(base); r += f * float(index % base); index /= base; }
    return r;
}

nue_upscale_s* resolve(nue_upscale up) {
    Registry& r = R();
    return r.live.count(up) ? up : nullptr;   // caller holds the registry lock
}

void NUE_CALL on_gfx_event(void*, nue_gfx gfx, nue_gfx_notification what, int32_t, int32_t) {
    if (what != NUE_GFX_NOTIFY_DESTROYING) return;
    Registry& r = R();
    std::vector<nue_upscale> doomed;
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        for (nue_upscale u : r.live) if (u->gfx == gfx) doomed.push_back(u);
        for (nue_upscale u : doomed) r.live.erase(u);
        r.watched.erase(gfx);
    }
    for (nue_upscale u : doomed) {
        if (u->ops && u->ops->destroy) u->ops->destroy(u->impl);
        delete u;
    }
}

}  // namespace

extern "C" {

nue_result nue_internal_register_upscaler(const nue_upscaler_ops* ops) {
    if (!ops || ops->struct_size < sizeof(nue_upscaler_ops) || !ops->create || !ops->dispatch || !ops->name || ops->id == NUE_UPSCALER_AUTO)
        return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_internal_register_upscaler: a provider needs a name, an id, create and dispatch");
    Registry& r = R();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (find_ops_locked(r, ops->id)) return nuei::fail(NUE_ERR_ALREADY_EXISTS, "upscaler id %d is already registered", int(ops->id));
    r.providers.push_back(ops);
    return NUE_OK;
}

void nue_internal_reset_upscalers(void) {
    Registry& r = R();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.providers.assign(1, &kNone);
}

NUE_API const char* NUE_CALL nue_upscaler_name(nue_upscaler u) {
    switch (u) {
        case NUE_UPSCALER_AUTO: return "Auto";
        case NUE_UPSCALER_NONE: return "None";
        case NUE_UPSCALER_BILINEAR: return "Bilinear";
        case NUE_UPSCALER_BICUBIC: return "Bicubic";
        case NUE_UPSCALER_LANCZOS: return "Lanczos";
        case NUE_UPSCALER_CAS: return "FidelityFX CAS";
        case NUE_UPSCALER_FSR1: return "FSR 1";
        case NUE_UPSCALER_NIS: return "NVIDIA Image Scaling";
        case NUE_UPSCALER_FSR2: return "FSR 2";
        case NUE_UPSCALER_FSR3: return "FSR 3";
        case NUE_UPSCALER_FSR4: return "FSR 4";
        case NUE_UPSCALER_XESS: return "XeSS";
        case NUE_UPSCALER_DLSS: return "DLSS";
        case NUE_UPSCALER_ARM_ASR: return "Arm ASR";
        case NUE_UPSCALER_METALFX_SPATIAL: return "MetalFX Spatial";
        case NUE_UPSCALER_METALFX_TEMPORAL: return "MetalFX Temporal";
        case NUE_UPSCALER_SGSR1: return "Snapdragon GSR 1";
        case NUE_UPSCALER_SGSR2: return "Snapdragon GSR 2";
        case NUE_UPSCALER_ANF: return "Adreno Neural Fusion";
        default: return u >= NUE_UPSCALER_PLUGIN_BASE ? "plugin" : "?";
    }
}

NUE_API float NUE_CALL nue_upscale_quality_scale(nue_upscale_quality q, float custom) {
    switch (q) {
        case NUE_UPSCALE_NATIVE_AA: return 1.0f;
        case NUE_UPSCALE_ULTRA_QUALITY: return 1.3f;
        case NUE_UPSCALE_QUALITY: return 1.5f;
        case NUE_UPSCALE_BALANCED: return 1.7f;
        case NUE_UPSCALE_PERFORMANCE: return 2.0f;
        case NUE_UPSCALE_ULTRA_PERFORMANCE: return 3.0f;
        case NUE_UPSCALE_CUSTOM: return std::min(4.0f, std::max(1.0f, custom));
        default: return 1.0f;
    }
}

NUE_API nue_result NUE_CALL nue_upscale_list(nue_gfx gfx, nue_upscaler_info* infos, uint32_t capacity, uint32_t* out_count) {
    Registry& r = R();
    std::vector<const nue_upscaler_ops*> ops;
    { std::lock_guard<std::mutex> lock(r.mutex); ops = r.providers; }
    if (out_count) *out_count = uint32_t(ops.size());
    for (uint32_t i = 0; infos && i < capacity && i < ops.size(); ++i) {
        const uint32_t keep = infos[i].struct_size;
        nue_upscaler_info tmp;
        probe_ops(ops[i], gfx, &tmp);
        std::memcpy(&infos[i], &tmp, keep && keep < sizeof(tmp) ? keep : sizeof(tmp));
        if (keep) infos[i].struct_size = keep;
    }
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_upscale_create(nue_gfx gfx, const nue_upscale_desc* desc, nue_upscale* out) {
    if (!gfx || !desc || !out || desc->struct_size < offsetof(nue_upscale_desc, reserved)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_create: null argument or short descriptor");
    *out = nullptr;
    if (desc->output_width <= 0 || desc->output_height <= 0) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_create: output size must be the backbuffer pixel size");
    if (desc->quality > NUE_UPSCALE_CUSTOM || desc->framegen > NUE_FRAMEGEN_X4) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_create: unknown quality or frame generation mode");
    Registry& r = R();
    std::vector<const nue_upscaler_ops*> all;
    { std::lock_guard<std::mutex> lock(r.mutex); all = r.providers; }

    // AUTO: frame generation is a wish, not a filter: the best provider the application can feed is chosen and the level is lowered to what it offers
    auto fits = [&](const nue_upscaler_info& i) { return i.available && (i.caps & kNeedsMask & ~desc->provides) == 0; };
    const nue_upscaler_ops* chosen = nullptr;
    nue_upscaler_info info;
    if (desc->upscaler == NUE_UPSCALER_AUTO) {
        for (nue_upscaler want : kAutoOrder) {
            for (const nue_upscaler_ops* o : all) {
                if (o->id != want) continue;
                nue_upscaler_info i;
                probe_ops(o, gfx, &i);
                if (fits(i)) { chosen = o; info = i; break; }
            }
            if (chosen) break;
        }
        if (!chosen) {   // third-party providers, then NONE; framegen cannot be honoured by NONE
            for (const nue_upscaler_ops* o : all) {
                if (o->id < NUE_UPSCALER_PLUGIN_BASE) continue;
                nue_upscaler_info i;
                probe_ops(o, gfx, &i);
                if (fits(i)) { chosen = o; info = i; break; }
            }
        }
        if (!chosen) { chosen = &kNone; probe_ops(chosen, gfx, &info); }
    } else {
        for (const nue_upscaler_ops* o : all) if (o->id == desc->upscaler) chosen = o;
        if (!chosen) return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' is not registered", nue_upscaler_name(desc->upscaler));
        probe_ops(chosen, gfx, &info);
        if (!info.available) return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' is not available: %s", info.name, info.reason);
        if (desc->framegen > info.max_framegen) return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' has no frame generation of that level", info.name);
        if ((info.caps & kNeedsMask & ~desc->provides) != 0) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "upscaler '%s' needs inputs (depth, motion, jitter or exposure) that desc.provides does not list", info.name);
    }

    auto* u = new nue_upscale_s();
    u->gfx = gfx;
    u->ops = chosen;
    u->info = info;
    std::memset(&u->desc, 0, sizeof(u->desc));
    std::memcpy(&u->desc, desc, std::min<size_t>(desc->struct_size, sizeof(u->desc)));
    u->desc.struct_size = sizeof(u->desc);
    u->desc.upscaler = chosen->id;
    if (u->desc.framegen > info.max_framegen) u->desc.framegen = info.max_framegen;   // AUTO ending on a provider without the requested level
    compute_render_size(*u);
    const nue_result cr = chosen->create(gfx, &u->desc, u->render_w, u->render_h, &u->impl);
    if (NUE_FAILED(cr)) { delete u; return cr; }

    bool watch = false;
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        r.live.insert(u);
        watch = r.watched.insert(gfx).second;
    }
    if (watch) nue_gfx_add_listener(gfx, on_gfx_event, nullptr);
    *out = u;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_upscale_destroy(nue_upscale up) {
    Registry& r = R();
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!resolve(up)) return;
        r.live.erase(up);
    }
    if (up->ops && up->ops->destroy) up->ops->destroy(up->impl);
    delete up;
}

#define UP_OR_RETURN(up, u)                                                                          \
    Registry& R_ = R();                                                                              \
    std::unique_lock<std::mutex> lock_(R_.mutex);                                                    \
    nue_upscale_s* u = resolve(up);                                                                  \
    if (!u) return NUE_ERR_INVALID_HANDLE

NUE_API nue_result NUE_CALL nue_upscale_get_info(nue_upscale up, nue_upscaler_info* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    UP_OR_RETURN(up, u);
    const uint32_t keep = out->struct_size;
    std::memcpy(out, &u->info, keep && keep < sizeof(u->info) ? keep : sizeof(u->info));
    if (keep) out->struct_size = keep;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_upscale_get_render_size(nue_upscale up, int32_t* w, int32_t* h) {
    UP_OR_RETURN(up, u);
    if (w) *w = u->render_w;
    if (h) *h = u->render_h;
    return NUE_OK;
}

static nue_result reconfigure(nue_upscale_s* u, std::unique_lock<std::mutex>& lock) {
    compute_render_size(*u);
    const nue_upscale_desc d = u->desc;
    const int32_t rw = u->render_w, rh = u->render_h;
    void* impl = u->impl;
    const nue_upscaler_ops* ops = u->ops;
    lock.unlock();
    return ops->configure ? ops->configure(impl, &d, rw, rh) : NUE_OK;
}

NUE_API nue_result NUE_CALL nue_upscale_set_output_size(nue_upscale up, int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return NUE_ERR_INVALID_ARGUMENT;
    UP_OR_RETURN(up, u);
    if (u->desc.output_width == width && u->desc.output_height == height) return NUE_OK_NOOP;
    u->desc.output_width = width; u->desc.output_height = height;
    return reconfigure(u, lock_);
}

NUE_API nue_result NUE_CALL nue_upscale_set_quality(nue_upscale up, nue_upscale_quality quality, float custom_scale) {
    if (quality > NUE_UPSCALE_CUSTOM) return NUE_ERR_INVALID_ARGUMENT;
    UP_OR_RETURN(up, u);
    if (u->desc.quality == quality && (quality != NUE_UPSCALE_CUSTOM || u->desc.custom_scale == custom_scale)) return NUE_OK_NOOP;
    u->desc.quality = quality; u->desc.custom_scale = custom_scale;
    return reconfigure(u, lock_);
}

NUE_API nue_result NUE_CALL nue_upscale_set_framegen(nue_upscale up, nue_framegen_mode mode) {
    if (mode > NUE_FRAMEGEN_X4) return NUE_ERR_INVALID_ARGUMENT;
    UP_OR_RETURN(up, u);
    if (mode > u->info.max_framegen) return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' has no frame generation of that level", u->info.name);
    if (u->desc.framegen == mode) return NUE_OK_NOOP;
    u->desc.framegen = mode;
    return reconfigure(u, lock_);
}

NUE_API uint32_t NUE_CALL nue_upscale_get_jitter_phase_count(nue_upscale up) {
    Registry& r = R();
    std::lock_guard<std::mutex> lock(r.mutex);
    nue_upscale_s* u = resolve(up);
    if (!u || !(u->info.caps & NUE_UPSCALE_CAP_TEMPORAL)) return 0;
    const float s = float(u->desc.output_width) / float(u->render_w);
    return uint32_t(std::ceil(8.0f * s * s));
}

NUE_API nue_result NUE_CALL nue_upscale_get_jitter(nue_upscale up, uint32_t frame_index, float* x, float* y) {
    const uint32_t phases = nue_upscale_get_jitter_phase_count(up);
    float jx = 0, jy = 0;
    if (phases) {
        const uint32_t i = frame_index % phases + 1;
        jx = halton(i, 2) - 0.5f;
        jy = halton(i, 3) - 0.5f;
    } else {
        Registry& r = R();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!resolve(up)) return NUE_ERR_INVALID_HANDLE;
    }
    if (x) *x = jx;
    if (y) *y = jy;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_upscale_dispatch(nue_upscale up, const nue_upscale_inputs* in) {
    if (!in || in->struct_size < offsetof(nue_upscale_inputs, reserved)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: null or short inputs");
    UP_OR_RETURN(up, u);
    const uint32_t caps = u->info.caps;
    const bool real = (caps & (NUE_UPSCALE_CAP_SPATIAL | NUE_UPSCALE_CAP_TEMPORAL)) != 0;
    if (real) {
        if (in->color == NUE_UPSCALE_NO_TEXTURE) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: no colour input");
        if (in->output == NUE_UPSCALE_NO_TEXTURE) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: no output target");
        if ((caps & NUE_UPSCALE_CAP_NEEDS_DEPTH) && in->depth == NUE_UPSCALE_NO_TEXTURE) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: '%s' needs the depth input", u->info.name);
        if ((caps & NUE_UPSCALE_CAP_NEEDS_MOTION) && in->motion == NUE_UPSCALE_NO_TEXTURE) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: '%s' needs the motion vector input", u->info.name);
        if ((caps & NUE_UPSCALE_CAP_NEEDS_EXPOSURE) && !(u->desc.flags & NUE_UPSCALE_AUTO_EXPOSURE) && in->exposure == NUE_UPSCALE_NO_TEXTURE && in->exposure_value == 0.0f)
            return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: '%s' needs an exposure texture or exposure_value", u->info.name);
    }
    // a caller built against an older header has a shorter struct: the provider always gets the full one, the missing tail as zeros
    nue_upscale_inputs full;
    std::memset(&full, 0, sizeof(full));
    std::memcpy(&full, in, std::min<size_t>(in->struct_size, sizeof(full)));
    full.struct_size = sizeof(full);
    if (full.output_x < 0 || full.output_y < 0) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output_x / output_y must be >= 0");
    if (full.color_width < 0 || full.color_height < 0) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: color_width / color_height must be >= 0");
    if ((caps & NUE_UPSCALE_CAP_TEMPORAL) && (full.color_width || full.color_height) && (full.color_width != u->render_w || full.color_height != u->render_h))
        return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: '%s' is temporal and needs the colour at the render size %dx%d, not %dx%d", u->info.name, u->render_w, u->render_h,
                          full.color_width, full.color_height);
    ++u->frames;
    const nue_upscaler_ops* ops = u->ops;
    void* impl = u->impl;
    lock_.unlock();
    return ops->dispatch(impl, &full);
}

}  // extern "C"

// ---- menu helper: stable keys, settings in the config store, creation with fallback -----------------------------------------------------------------------

namespace {
struct KeyName { nue_upscaler id; const char* key; };
const KeyName kUpscalerKeys[] = {
    {NUE_UPSCALER_AUTO, "auto"}, {NUE_UPSCALER_NONE, "none"}, {NUE_UPSCALER_BILINEAR, "bilinear"}, {NUE_UPSCALER_BICUBIC, "bicubic"}, {NUE_UPSCALER_LANCZOS, "lanczos"},
    {NUE_UPSCALER_CAS, "cas"}, {NUE_UPSCALER_FSR1, "fsr1"}, {NUE_UPSCALER_NIS, "nis"}, {NUE_UPSCALER_FSR2, "fsr2"}, {NUE_UPSCALER_FSR3, "fsr3"}, {NUE_UPSCALER_FSR4, "fsr4"},
    {NUE_UPSCALER_XESS, "xess"}, {NUE_UPSCALER_DLSS, "dlss"},
    {NUE_UPSCALER_ARM_ASR, "arm_asr"}, {NUE_UPSCALER_METALFX_SPATIAL, "metalfx_spatial"}, {NUE_UPSCALER_METALFX_TEMPORAL, "metalfx_temporal"},
    {NUE_UPSCALER_SGSR1, "sgsr1"}, {NUE_UPSCALER_SGSR2, "sgsr2"}, {NUE_UPSCALER_ANF, "anf"}};
const char* const kQualityNames[] = {"native_aa", "ultra_quality", "quality", "balanced", "performance", "ultra_performance", "custom"};
const char* const kFramegenNames[] = {"off", "x2", "x3", "x4"};

const char* const kKeyUpscaler = "gfx.upscale.upscaler";
const char* const kKeyQuality = "gfx.upscale.quality";
const char* const kKeyCustom = "gfx.upscale.custom_scale";
const char* const kKeySharp = "gfx.upscale.sharpness";
const char* const kKeyFramegen = "gfx.upscale.framegen";

std::string config_string(const char* key) {
    char buf[64];
    size_t n = 0;
    if (NUE_FAILED(nue_config_get_string(key, "", buf, sizeof(buf), &n))) return {};
    return buf;
}
}  // namespace

extern "C" {

NUE_API const char* NUE_CALL nue_upscaler_key(nue_upscaler u) {
    for (const KeyName& k : kUpscalerKeys) if (k.id == u) return k.key;
    return "unknown";   // plugin ids have no stable key: they are not persisted by name
}
NUE_API const char* NUE_CALL nue_upscale_quality_name(nue_upscale_quality q) { return q <= NUE_UPSCALE_CUSTOM ? kQualityNames[q] : "unknown"; }
NUE_API const char* NUE_CALL nue_framegen_name(nue_framegen_mode m) { return m <= NUE_FRAMEGEN_X4 ? kFramegenNames[m] : "unknown"; }

NUE_API nue_upscaler NUE_CALL nue_upscaler_from_key(const char* key) {
    if (!key) return NUE_UPSCALER_AUTO;
    for (const KeyName& k : kUpscalerKeys) if (std::strcmp(k.key, key) == 0) return k.id;
    return NUE_UPSCALER_AUTO;
}
NUE_API nue_upscale_quality NUE_CALL nue_upscale_quality_from_name(const char* name) {
    if (!name) return NUE_UPSCALE_QUALITY;
    for (uint32_t i = 0; i <= NUE_UPSCALE_CUSTOM; ++i) if (std::strcmp(kQualityNames[i], name) == 0) return nue_upscale_quality(i);
    return NUE_UPSCALE_QUALITY;
}
NUE_API nue_framegen_mode NUE_CALL nue_framegen_from_name(const char* name) {
    if (!name) return NUE_FRAMEGEN_OFF;
    for (uint32_t i = 0; i <= NUE_FRAMEGEN_X4; ++i) if (std::strcmp(kFramegenNames[i], name) == 0) return nue_framegen_mode(i);
    return NUE_FRAMEGEN_OFF;
}

NUE_API nue_result NUE_CALL nue_upscale_settings_load(nue_upscale_settings* out) {
    if (!out || out->struct_size < offsetof(nue_upscale_settings, reserved)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_settings_load: null or short struct");
    const uint32_t keep = out->struct_size;
    nue_upscale_settings s;
    std::memset(&s, 0, sizeof(s));
    s.struct_size = sizeof(s);
    s.upscaler = nue_upscaler_from_key(config_string(kKeyUpscaler).c_str());
    s.quality = nue_upscale_quality_from_name(config_string(kKeyQuality).c_str());
    s.custom_scale = float(nue_config_get_double(kKeyCustom, 1.5));
    s.sharpness = float(std::min(1.0, std::max(0.0, nue_config_get_double(kKeySharp, 0.5))));
    s.framegen = nue_framegen_from_name(config_string(kKeyFramegen).c_str());
    std::memcpy(out, &s, keep < sizeof(s) ? keep : sizeof(s));
    out->struct_size = keep;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_upscale_settings_save(const nue_upscale_settings* s) {
    if (!s || s->struct_size < offsetof(nue_upscale_settings, reserved)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_settings_save: null or short struct");
    if (s->quality > NUE_UPSCALE_CUSTOM || s->framegen > NUE_FRAMEGEN_X4) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_settings_save: unknown quality or frame generation mode");
    if (s->upscaler >= NUE_UPSCALER_PLUGIN_BASE) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_settings_save: plugin providers have no stable key");
    nue_result r = nue_config_set_string(kKeyUpscaler, nue_upscaler_key(s->upscaler));
    if (NUE_FAILED(r)) return r;
    r = nue_config_set_string(kKeyQuality, nue_upscale_quality_name(s->quality));
    if (NUE_FAILED(r)) return r;
    r = nue_config_set_double(kKeyCustom, double(s->custom_scale));
    if (NUE_FAILED(r)) return r;
    r = nue_config_set_double(kKeySharp, double(std::min(1.0f, std::max(0.0f, s->sharpness))));
    if (NUE_FAILED(r)) return r;
    return nue_config_set_string(kKeyFramegen, nue_framegen_name(s->framegen));
}

NUE_API nue_result NUE_CALL nue_upscale_create_from_settings(nue_gfx gfx, const nue_upscale_settings* s, int32_t w, int32_t h, uint32_t provides, uint32_t flags, nue_upscale* out) {
    if (!s || s->struct_size < offsetof(nue_upscale_settings, reserved)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_create_from_settings: null or short settings");
    nue_upscale_desc d;
    NUE_STRUCT_INIT(&d);
    d.upscaler = s->upscaler;
    d.quality = s->quality;
    d.custom_scale = s->custom_scale;
    d.output_width = w; d.output_height = h;
    d.flags = flags;
    d.provides = provides;
    d.sharpness = s->sharpness;
    d.framegen = s->framegen;
    nue_result r = nue_upscale_create(gfx, &d, out);
    if (r == NUE_ERR_UNSUPPORTED || (r == NUE_ERR_INVALID_ARGUMENT && d.upscaler != NUE_UPSCALER_AUTO && w > 0 && h > 0 && gfx)) {
        // the saved provider is not usable on this device (or the game cannot feed it): same rule as AUTO
        d.upscaler = NUE_UPSCALER_AUTO;
        r = nue_upscale_create(gfx, &d, out);
    }
    return r;
}

}  // extern "C"

extern "C" {

NUE_API nue_result NUE_CALL nue_upscale_get_stats(nue_upscale up, nue_upscale_stats* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    UP_OR_RETURN(up, u);
    nue_upscale_stats st;
    std::memset(&st, 0, sizeof(st));
    st.struct_size = sizeof(st);
    st.frames_rendered = u->frames;
    const nue_upscaler_ops* ops = u->ops;
    void* impl = u->impl;
    lock_.unlock();
    if (ops->stats) { nue_upscale_stats ps; std::memset(&ps, 0, sizeof(ps)); ps.struct_size = sizeof(ps); if (NUE_SUCCEEDED(ops->stats(impl, &ps))) { st.frames_generated = ps.frames_generated; st.gpu_ms = ps.gpu_ms; } }
    const uint32_t keep = out->struct_size;
    std::memcpy(out, &st, keep && keep < sizeof(st) ? keep : sizeof(st));
    if (keep) out->struct_size = keep;
    return NUE_OK;
}

}  // extern "C"

namespace nuei {
void upscale_registry_init() { (void)R(); }
}  // namespace nuei
