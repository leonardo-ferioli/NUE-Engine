// ANF: Qualcomm Adreno Neural Fusion super resolution (machine learning, temporal), Android + Vulkan + Adreno only. Qualcomm ships it as a binary,
// lib/arm64-v8a/libanf.so, under the "QTI No-Login Binary License" (binary-only redistribution, only on Qualcomm platforms, the licence file must ship with it):
// NUE does not contain or redistribute it. The game packages libanf.so in its APK (lib/arm64-v8a); this provider loads it at run time with dlopen and uses
// Qualcomm's public headers (anf/public/*.h, BSD-3-Clause, SnapdragonGameStudios/adreno-neural-fusion 2f29921da1453acd2fa428cfa05db15e9ef39a85).
//
// Flow (INTEGRATION-GUIDE.md of that repository):
//   1. Before the Vulkan device exists (gfx pre-device hook, registered by anf_register_pre_device_hook from nue_upscale_builtin_providers): dlopen
//      libanf.so, GetAnfFunctions, CreateInstance, QueryTechniqueRequirements(SR); its instance / device extensions go to nue_gfx_add_vulkan_extension.
//   2. First dispatch, inside a gfx native pass (bgfx's VkCommandBuffer; VkInstance / VkPhysicalDevice / VkDevice): SetInstanceClientAPIAdapterInfo,
//      IsTechniqueSupported, the resource requirements (formats, usage, external memory) checked against the bgfx images, CreateTechnique in RECORDED mode.
//   3. Every dispatch: a bgfx pass converts NUE's motion vectors (render pixels) to ANF's UV displacement (shaders/fs_anf_motion.sc, view 240); the native pass
//      after view 240 records ANF's work (colour, depth, motion -> output) into bgfx's command buffer; a bgfx pass (view 241) copies ANF's output into the
//      caller's target at output_x / output_y.
// Only ANF_SR_QUALITY_MODE_PERFORMANCE exists (exactly 2x per axis): quality_scale is always 2. Frame generation (anf_fg.h) is not used.
// NOT RUN ANYWHERE: no Android device has run NUE yet and ANF needs an Adreno GPU; this file is only compiled (Android CI). Unverified assumptions: the jitter
// sign (NUE's convention: the colour at pixel i shows the scene at i + 0.5 - jitter, passed as is), that bgfx's images carry the usage flags ANF asks for (they
// are compared with what bgfx creates: sampled + transfer for game textures, + storage / colour attachment for this provider's own), and that destroying a
// technique four frames after its last dispatch is late enough. On every other platform the provider is registered and its probe says why it is unavailable.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "../probe_util.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#if defined(__ANDROID__) && defined(NUE_HAS_GFX)
#define NUE_ANF_ENABLED 1
#include <dlfcn.h>
#include <bgfx/bgfx.h>

#include "public/anf.h"
#include "public/anf_types_vk.h"
#include "../shaders/generated/vs_upscale.bin.h"
#include "../shaders/generated/fs_bilinear.bin.h"
#include "../shaders/generated/fs_anf_motion.bin.h"
#else
#define NUE_ANF_ENABLED 0
#endif

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

// ANF reads colour, depth, motion and the jitter; it exposes no exposure, reactive mask, sharpening or HDR; it runs a neural network
uint32_t anf_caps() { return (kTemporalCaps & ~(NUE_UPSCALE_CAP_HDR | NUE_UPSCALE_CAP_REACTIVE_MASK | NUE_UPSCALE_CAP_NEEDS_EXPOSURE)) | NUE_UPSCALE_CAP_ML; }

float anf_quality_scale(nue_upscale_quality, float) { return 2.0f; }   // ANF_SR_QUALITY_MODE_PERFORMANCE: 2.0x per axis, the only mode

#if NUE_ANF_ENABLED

// ---- the runtime (process-wide: one ANF instance binds to one Vulkan device)
struct Runtime {
    std::mutex m;
    bool tried = false;                 // the pre-device hook ran for a Vulkan device
    void* lib = nullptr;
    AnfFunctions fn{};
    AnfInstance inst = nullptr;
    const AnfTechniqueRequirements* req = nullptr;   // owned by ANF
    VkQueueFlags queue_flags = 0;
    int supported = -1;                 // IsTechniqueSupported on the live device: -1 not asked yet, 0 no, 1 yes
    bool adapter_set = false;
    char why[96] = "";                  // why ANF is unusable on this device (empty: no known reason)
};
Runtime& rt() {
    static Runtime* r = new Runtime();   // never destroyed: libanf.so stays loaded for the life of the process
    return *r;
}

void set_why(Runtime& r, const char* text) { std::snprintf(r.why, sizeof(r.why), "%s", text); }

void NUE_CALL pre_device(void*, nue_renderer renderer) {
    if (renderer != NUE_RENDERER_VULKAN) return;
    Runtime& r = rt();
    std::lock_guard<std::mutex> lock(r.m);
    if (r.tried) return;
    r.tried = true;
    r.lib = dlopen("libanf.so", RTLD_NOW | RTLD_LOCAL);
    if (!r.lib) {
        set_why(r, "libanf.so not found (Qualcomm's binary: the game ships it in its APK, NUE does not)");
        return;
    }
    using GetFns = void (*)(AnfFunctions*);
    auto get = reinterpret_cast<GetFns>(dlsym(r.lib, "GetAnfFunctions"));
    if (!get) {
        set_why(r, "libanf.so has no GetAnfFunctions");
        return;
    }
    get(&r.fn);
    if (!r.fn.CreateInstance || !r.fn.QueryTechniqueRequirements || !r.fn.SetInstanceClientAPIAdapterInfo || !r.fn.IsTechniqueSupported ||
        !r.fn.QueryTechniqueResourceRequirements || !r.fn.CreateTechnique || !r.fn.DispatchTechnique || !r.fn.DestroyTechnique) {
        set_why(r, "libanf.so lacks an entry point NUE uses");
        return;
    }
    AnfApplicationInfo app{};
    app.header.type = ANF_STYPE_APPLICATION_INFO;
    app.pEngineName = "NUE";
    AnfInstanceCreateInfo ci{};
    ci.header.type = ANF_STYPE_INSTANCE_CREATE_INFO;
    ci.logLevel = ANF_LOG_LEVEL_NONE;
    ci.clientApi = ANF_CLIENT_API_VULKAN;
    ci.pApplicationInfo = &app;
    if (r.fn.CreateInstance(&ci, &r.inst) != ANF_RESULT_SUCCESS || !r.inst) {
        set_why(r, "ANF CreateInstance failed");
        return;
    }
    const AnfTechniqueRequirements* req = nullptr;
    if (r.fn.QueryTechniqueRequirements(r.inst, ANF_TECHNIQUE_ID_SR_TEMPORAL, &req) != ANF_RESULT_SUCCESS || !req ||
        req->header.type != ANF_STYPE_TECHNIQUE_REQUIREMENTS || !req->pClientApiRequirements ||
        req->pClientApiRequirements->type != ANF_STYPE_TECHNIQUE_VULKAN_API_REQUIREMENTS) {
        set_why(r, "ANF super resolution requirements unavailable");
        return;
    }
    r.req = req;
    const auto* vk = reinterpret_cast<const AnfTechniqueVulkanApiRequirements*>(req->pClientApiRequirements);
    for (uint32_t i = 0; i < vk->numInstanceExtensions; ++i) nue_gfx_add_vulkan_extension(vk->ppInstanceExtensions[i], NUE_FALSE);
    for (uint32_t i = 0; i < vk->numDeviceExtensions; ++i) nue_gfx_add_vulkan_extension(vk->ppDeviceExtensions[i], NUE_TRUE);
    r.queue_flags = vk->techniqueQueueFlags;
}

AnfFormat anf_format_of(uint32_t vk_format) {
    switch (VkFormat(vk_format)) {
        case VK_FORMAT_R8G8B8A8_UNORM: return ANF_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return ANF_FORMAT_B10G11R11_UFLOAT;
        case VK_FORMAT_D32_SFLOAT: return ANF_FORMAT_D32_FLOAT;
        case VK_FORMAT_D24_UNORM_S8_UINT: return ANF_FORMAT_D24S8_UNORM;
        case VK_FORMAT_R16G16_SFLOAT: return ANF_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return ANF_FORMAT_R16G16B16A16_FLOAT;
        default: return ANF_FORMAT_UNKNOWN;
    }
}

// ---- one technique (per upscaler handle); shared with the native passes that use it
struct Technique {
    AnfTechnique t = nullptr;
    bool failed = false;
    char why[96] = "";
    uint32_t last_frame = 0;            // nue_gfx_native_pass.frame_index of its last dispatch
};

struct PassData {
    std::shared_ptr<Technique> tech;
    uint32_t color = 0, depth = 0, motion = 0, output = 0;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
    float jx = 0.0f, jy = 0.0f;
    bool reset = false;
};

std::mutex g_mutex;
std::vector<std::shared_ptr<Technique>> g_retired;   // destroyed handles' techniques, freed by a later native pass

bool fill_resource(nue_gfx gfx, uint32_t texture, AnfResourceLabel label, int32_t w, int32_t h, AnfResourceParamDesc* d, Technique& tech) {
    nue_gfx_native_texture nt;
    std::memset(&nt, 0, sizeof(nt));
    nt.struct_size = sizeof(nt);
    if (NUE_FAILED(nue_gfx_get_native_texture(gfx, texture, &nt)) || !nt.resource) {
        tech.failed = true;
        std::snprintf(tech.why, sizeof(tech.why), "no VkImage for bgfx texture %u", texture);
        return false;
    }
    const AnfFormat f = anf_format_of(nt.native_format);
    if (f == ANF_FORMAT_UNKNOWN) {
        tech.failed = true;
        std::snprintf(tech.why, sizeof(tech.why), "ANF takes no VkFormat %u (resource label %u)", nt.native_format, unsigned(label));
        return false;
    }
    std::memset(d, 0, sizeof(*d));
    d->header.type = ANF_STYPE_RESOURCE_PARAM_DESC;
    d->resourceLabel = label;
    d->resourceDesc.header.type = ANF_STYPE_RESOURCE_DESC;
    d->resourceDesc.type = ANF_RESOURCE_TYPE_TEXTURE2D;
    d->resourceDesc.format = f;
    d->resourceDesc.layout = nt.state;   // the VkImageLayout bgfx left it in; ANF leaves it there
    d->resourceDesc.textureDims.width = uint32_t(w);
    d->resourceDesc.textureDims.height = uint32_t(h);
    d->resourceDesc.textureDims.numArrayLayers = 1;
    d->resourceDesc.textureDims.mipCount = 1;
    d->resourceDesc.resource = reinterpret_cast<AnfClientResource>(static_cast<uintptr_t>(nt.resource));
    return true;
}

// The usage bgfx gives a texture: every bgfx image is sampled and a transfer source / destination; this provider's own (motion, output) are also storage and
// colour attachments. Inputs the game created are assumed to be sampled-only (the worst case).
bool usage_satisfied(AnfResourceLabel label, VkImageUsageFlags need) {
    VkImageUsageFlags have = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (label == ANF_RESOURCE_LABEL_MOTION_VECTORS || label == ANF_RESOURCE_LABEL_OUTPUT_COLOR)
        have |= VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    return (need & ~have) == 0;
}

bool check_requirements(Runtime& r, const AnfResourceParamDesc* res, uint32_t n, Technique& tech) {
    for (uint32_t i = 0; i < r.req->numRequiredResources; ++i) {
        const AnfResourceLabel label = r.req->pRequiredResources[i];
        const AnfResourceRequirements* rr = nullptr;
        if (r.fn.QueryTechniqueResourceRequirements(r.inst, ANF_TECHNIQUE_ID_SR_TEMPORAL, label, &rr) != ANF_RESULT_SUCCESS || !rr ||
            rr->header.type != ANF_STYPE_RESOURCE_REQUIREMENTS) {
            std::snprintf(tech.why, sizeof(tech.why), "ANF resource requirements failed (label %u)", unsigned(label));
            return false;
        }
        const AnfResourceParamDesc* mine = nullptr;
        for (uint32_t k = 0; k < n; ++k)
            if (res[k].resourceLabel == label) mine = &res[k];
        if (!mine) {
            std::snprintf(tech.why, sizeof(tech.why), "ANF requires resource label %u, which NUE does not supply", unsigned(label));
            return false;
        }
        bool format_ok = false;
        for (uint32_t k = 0; k < rr->numSupportedFormats; ++k) format_ok = format_ok || rr->pSupportedFormats[k] == mine->resourceDesc.format;
        if (!format_ok) {
            std::snprintf(tech.why, sizeof(tech.why), "ANF does not take format %u for label %u", unsigned(mine->resourceDesc.format), unsigned(label));
            return false;
        }
        if (rr->pClientApiRequirements && rr->pClientApiRequirements->type == ANF_STYPE_RESOURCE_VULKAN_API_REQUIREMENTS) {
            const auto* vk = reinterpret_cast<const AnfResourceVulkanApiRequirements*>(rr->pClientApiRequirements);
            if (vk->externalMemoryType != 0) {
                std::snprintf(tech.why, sizeof(tech.why), "ANF asks for external-memory images (label %u); bgfx images have none", unsigned(label));
                return false;
            }
            if (!usage_satisfied(label, vk->imageUsageFlags)) {
                std::snprintf(tech.why, sizeof(tech.why), "ANF asks for image usage 0x%x (label %u) bgfx does not give", unsigned(vk->imageUsageFlags), unsigned(label));
                return false;
            }
        }
    }
    return true;
}

void NUE_CALL native_pass(void* userdata, nue_gfx gfx, const nue_gfx_native_pass* pass) {
    std::unique_ptr<PassData> pd(static_cast<PassData*>(userdata));
    Runtime& r = rt();
    // techniques of destroyed handles: freed once four frames have passed since their last dispatch (ANF: no dispatch may still be executing)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (size_t i = 0; i < g_retired.size();) {
            Technique& t = *g_retired[i];
            if (!t.t || pass->frame_index - t.last_frame >= 4u) {
                if (t.t) r.fn.DestroyTechnique(r.inst, t.t);
                t.t = nullptr;
                g_retired.erase(g_retired.begin() + long(i));
            } else {
                ++i;
            }
        }
    }
    Technique& tech = *pd->tech;
    if (tech.failed || pass->renderer != NUE_RENDERER_VULKAN) return;
    std::lock_guard<std::mutex> lock(r.m);
    if (!r.inst || !r.req) {
        tech.failed = true;
        std::snprintf(tech.why, sizeof(tech.why), "%s", r.why[0] ? r.why : "ANF was not set up before the Vulkan device was created");
        return;
    }
    if (!r.adapter_set) {
        AnfAdapterInfoVulkan adapter{};
        adapter.header.type = ANF_STYPE_ADAPTER_INFO_VULKAN;
        adapter.instance = reinterpret_cast<VkInstance>(static_cast<uintptr_t>(pass->vk_instance));
        adapter.physicalDevice = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(pass->vk_physical_device));
        adapter.device = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(pass->device));
        r.supported = r.fn.IsTechniqueSupported(r.inst, ANF_TECHNIQUE_ID_SR_TEMPORAL, &adapter.header) == ANF_RESULT_SUCCESS ? 1 : 0;
        if (!r.supported) set_why(r, "ANF super resolution is not supported on this GPU / driver");
        else if (r.fn.SetInstanceClientAPIAdapterInfo(r.inst, &adapter.header) != ANF_RESULT_SUCCESS) {
            r.supported = 0;
            set_why(r, "ANF SetInstanceClientAPIAdapterInfo failed");
        }
        r.adapter_set = true;
    }
    if (r.supported != 1) {
        tech.failed = true;
        std::snprintf(tech.why, sizeof(tech.why), "%s", r.why);
        return;
    }
    AnfResourceParamDesc res[4];
    if (!fill_resource(gfx, pd->color, ANF_RESOURCE_LABEL_INPUT_COLOR, pd->rw, pd->rh, &res[0], tech) ||
        !fill_resource(gfx, pd->depth, ANF_RESOURCE_LABEL_DEPTH, pd->rw, pd->rh, &res[1], tech) ||
        !fill_resource(gfx, pd->motion, ANF_RESOURCE_LABEL_MOTION_VECTORS, pd->rw, pd->rh, &res[2], tech) ||
        !fill_resource(gfx, pd->output, ANF_RESOURCE_LABEL_OUTPUT_COLOR, pd->ow, pd->oh, &res[3], tech))
        return;
    if (!tech.t) {
        if (!check_requirements(r, res, 4, tech)) {
            tech.failed = true;
            return;
        }
        AnfTechniqueVulkanCreateInfo vk_ci{};
        vk_ci.header.type = ANF_STYPE_TECHNIQUE_VULKAN_CREATE_INFO;
        AnfSRCreateInfo sr{};
        sr.header.type = ANF_STYPE_SR_CREATE_INFO;
        sr.inputSize.width = uint32_t(pd->rw);
        sr.inputSize.height = uint32_t(pd->rh);
        sr.outputSize.width = uint32_t(pd->ow);
        sr.outputSize.height = uint32_t(pd->oh);
        AnfTechniqueCreateInfo ci{};
        ci.header.type = ANF_STYPE_TECHNIQUE_CREATE_INFO;
        ci.techniqueId = ANF_TECHNIQUE_ID_SR_TEMPORAL;
        ci.flags = 0;   // recorded mode: ANF records into bgfx's command buffer
        ci.maxInFlight = 4;
        ci.pClientApiCreateInfo = &vk_ci.header;
        ci.pTechniqueGroupCreateInfo = &sr.header;
        if (r.fn.CreateTechnique(r.inst, &ci, &tech.t) != ANF_RESULT_SUCCESS || !tech.t) {
            tech.t = nullptr;
            tech.failed = true;
            std::snprintf(tech.why, sizeof(tech.why), "ANF CreateTechnique failed (%dx%d -> %dx%d)", pd->rw, pd->rh, pd->ow, pd->oh);
            return;
        }
        pd->reset = true;
    }
    AnfSRDispatch sr_dispatch{};
    sr_dispatch.header.type = ANF_STYPE_SR_DISPATCH;
    sr_dispatch.jitterOffset.x = pd->jx;
    sr_dispatch.jitterOffset.y = pd->jy;
    AnfTechniqueDispatchInfo di{};
    di.header.type = ANF_STYPE_TECHNIQUE_DISPATCH_INFO;
    di.commandList = reinterpret_cast<AnfClientCommandList>(static_cast<uintptr_t>(pass->command_list));
    di.pResources = res;
    di.numResources = 4;
    di.reset = pd->reset ? ANF_TRUE : ANF_FALSE;
    di.pTechniqueGroupDispatchInfo = &sr_dispatch.header;
    if (r.fn.DispatchTechnique(tech.t, &di) != ANF_RESULT_SUCCESS) {
        tech.failed = true;
        std::snprintf(tech.why, sizeof(tech.why), "ANF DispatchTechnique failed");
        return;
    }
    tech.last_frame = pass->frame_index;
}

// ---- bgfx side (render thread)
constexpr bgfx::ViewId kViewMotion = 240, kViewCopy = 241;
const uint32_t kPointClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

bgfx::ShaderHandle spirv_shader(const uint8_t* p, uint32_t n) { return bgfx::createShader(bgfx::makeRef(p, n)); }

struct Gpu {
    bgfx::ProgramHandle motion = BGFX_INVALID_HANDLE, copy = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_color = BGFX_INVALID_HANDLE, u_params = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle mv = BGFX_INVALID_HANDLE;   // render size, RG16F, ANF's motion vectors
    bgfx::TextureHandle out = BGFX_INVALID_HANDLE;      // output size, RGBA16F, ANF writes it
    bgfx::FrameBufferHandle out_fb = BGFX_INVALID_HANDLE;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
    uint32_t generation = 0;
    bool ready = false;
};

void destroy_gpu(Gpu& g) {
    if (bgfx::isValid(g.out_fb)) bgfx::destroy(g.out_fb);
    if (bgfx::isValid(g.out)) bgfx::destroy(g.out);
    if (bgfx::isValid(g.mv)) bgfx::destroy(g.mv);
    if (bgfx::isValid(g.motion)) bgfx::destroy(g.motion);
    if (bgfx::isValid(g.copy)) bgfx::destroy(g.copy);
    if (bgfx::isValid(g.vb)) bgfx::destroy(g.vb);
    if (bgfx::isValid(g.s_color)) bgfx::destroy(g.s_color);
    if (bgfx::isValid(g.u_params)) bgfx::destroy(g.u_params);
    g = Gpu();
}

struct Vertex {
    float x, y, z, u, v;
};

bool create_gpu(Gpu& g) {
    g.motion = bgfx::createProgram(spirv_shader(vs_upscale_spv, sizeof(vs_upscale_spv)), spirv_shader(fs_anf_motion_spv, sizeof(fs_anf_motion_spv)), true);
    g.copy = bgfx::createProgram(spirv_shader(vs_upscale_spv, sizeof(vs_upscale_spv)), spirv_shader(fs_bilinear_spv, sizeof(fs_bilinear_spv)), true);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    g.s_color = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
    g.u_params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    return bgfx::isValid(g.motion) && bgfx::isValid(g.copy) && bgfx::isValid(g.vb);
}

void draw(Gpu& g, bgfx::ViewId view, const char* name, bgfx::FrameBufferHandle fb, uint16_t x, uint16_t y, int32_t w, int32_t h, bgfx::ProgramHandle p) {
    bgfx::setViewName(view, name);
    bgfx::setViewRect(view, x, y, uint16_t(w), uint16_t(h));
    bgfx::setViewFrameBuffer(view, fb);
    bgfx::setViewClear(view, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(view, nullptr, nullptr);
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(view, p);
}

#endif  // NUE_ANF_ENABLED

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscale_desc desc{};
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    bool reset_next = true;
#if NUE_ANF_ENABLED
    Gpu gpu;
    std::shared_ptr<Technique> tech = std::make_shared<Technique>();
#endif
};

void anf_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = anf_caps();
    info->renderers = 1u << NUE_RENDERER_VULKAN;
    info->max_framegen = NUE_FRAMEGEN_OFF;   // ANF frame generation exists (anf_fg.h) but is not wired
    info->available = NUE_FALSE;
#if NUE_ANF_ENABLED
    const DeviceFacts f = device_facts(gfx);
    if (!f.live) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a live Vulkan renderer on an Adreno GPU");
        return;
    }
    if (reason_wrong_renderer(f, 1u << NUE_RENDERER_VULKAN, "Vulkan", info)) return;
    if (f.vendor != 0 && f.vendor != kPciQualcomm) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a Qualcomm Adreno GPU (this GPU: PCI vendor 0x%04X)", f.vendor);
        return;
    }
    Runtime& r = rt();
    std::lock_guard<std::mutex> lock(r.m);
    if (r.inst && r.fn.QueryAnfVersion) {
        AnfVersion v{};
        if (r.fn.QueryAnfVersion(&v) == ANF_RESULT_SUCCESS) std::snprintf(info->version, sizeof(info->version), "%u.%u.%u", v.major, v.minor, v.build);
    }
    if (!r.tried) {
        std::snprintf(info->reason, sizeof(info->reason), "ANF was not set up before this Vulkan device was created");
        return;
    }
    if (!r.inst || !r.req || r.supported == 0) {
        std::snprintf(info->reason, sizeof(info->reason), "%s", r.why);
        return;
    }
    info->available = NUE_TRUE;
    std::snprintf(info->reason, sizeof(info->reason), r.supported == 1 ? "needs depth, motion vectors, jitter; 2x only"
                                                                         : "needs depth, motion vectors, jitter; 2x only; GPU support checked on first use");
#elif defined(__ANDROID__)
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "Android with a Qualcomm Adreno GPU only (Vulkan, libanf.so)");
#endif
}

nue_result check_desc(const nue_upscale_desc* desc) {
    if (desc->flags & NUE_UPSCALE_HDR) return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: HDR colour is not supported by NUE's ANF path");
    if (desc->flags & NUE_UPSCALE_INVERTED_DEPTH) return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: inverted depth is not supported (ANF has no such option)");
    if (desc->flags & NUE_UPSCALE_LOW_RES_MOTION) return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: motion vectors at the output size are not supported");
    return NUE_OK;
}

nue_result anf_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) {
#if NUE_ANF_ENABLED
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
    auto* im = new Impl();
    im->gfx = gfx;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    *out = im;
    return NUE_OK;
#else
    (void)gfx;
    (void)rw;
    (void)rh;
    (void)out;
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s': Android with a Qualcomm Adreno GPU only", nue_upscaler_name(desc->upscaler));
#endif
}

void anf_destroy(void* impl) {
    auto* im = static_cast<Impl*>(impl);
    if (!im) return;
#if NUE_ANF_ENABLED
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_retired.push_back(im->tech);   // ANF's technique is freed by a later native pass, once its last dispatch is done
    }
    // the bgfx objects are only valid on the render thread: they stay until bgfx shuts down when destroy is not called there (documented)
#endif
    delete im;
}

nue_result anf_configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    im->reset_next = true;
#if NUE_ANF_ENABLED
    {   // new sizes: a new technique (the old one is retired like a destroyed handle's)
        std::lock_guard<std::mutex> lock(g_mutex);
        g_retired.push_back(im->tech);
    }
    im->tech = std::make_shared<Technique>();
#endif
    return NUE_OK;
}

nue_result anf_dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if NUE_ANF_ENABLED
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    if (NUE_FAILED(nue_gfx_get_native(im->gfx, &n)) || !n.bgfx_initialized || n.renderer != NUE_RENDERER_VULKAN) return NUE_OK_NOOP;
    if (im->tech->failed) return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: %s", im->tech->why);
    const int32_t rw = im->render_w, rh = im->render_h, ow = im->desc.output_width, oh = im->desc.output_height;
    if (rw * 2 != ow || rh * 2 != oh)
        return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "ANF: the output must be exactly twice the render size (render %dx%d, output %dx%d)", rw, rh, ow, oh);
    if (in->output_x + ow > 65535 || in->output_y + oh > 65535) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: destination rectangle out of range");
    Gpu& g = im->gpu;
    if (g.ready && g.generation != n.generation) g = Gpu();   // the device was recreated: its objects are gone
    if (!g.ready) {
        if (!create_gpu(g)) {
            destroy_gpu(g);
            return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: cannot create its bgfx programs");
        }
        g.generation = n.generation;
        g.ready = true;
    }
    if (g.rw != rw || g.rh != rh || g.ow != ow || g.oh != oh) {
        if (bgfx::isValid(g.out_fb)) bgfx::destroy(g.out_fb);
        if (bgfx::isValid(g.out)) bgfx::destroy(g.out);
        if (bgfx::isValid(g.mv)) bgfx::destroy(g.mv);
        const uint64_t flags = BGFX_TEXTURE_RT | BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
        g.mv = bgfx::createFrameBuffer(uint16_t(rw), uint16_t(rh), bgfx::TextureFormat::RG16F, flags);
        g.out = bgfx::createTexture2D(uint16_t(ow), uint16_t(oh), false, 1, bgfx::TextureFormat::RGBA16F, flags);
        g.out_fb = bgfx::createFrameBuffer(1, &g.out, false);
        g.rw = rw;
        g.rh = rh;
        g.ow = ow;
        g.oh = oh;
        im->reset_next = true;
        if (!bgfx::isValid(g.mv) || !bgfx::isValid(g.out)) return nuei::fail(NUE_ERR_OUT_OF_MEMORY, "ANF: cannot create its motion / output targets");
    }
    // NUE's motion vectors (render pixels) -> ANF's UV displacement
    const float conv[12] = {float(rw), float(rh), 1.0f / float(rw), 1.0f / float(rh), float(rw), float(rh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setUniform(g.u_params, conv, 3);
    bgfx::setTexture(0, g.s_color, bgfx::TextureHandle{uint16_t(in->motion)}, kPointClamp);
    draw(g, kViewMotion, "nue anf motion", g.mv, 0, 0, rw, rh, g.motion);
    // ANF records into bgfx's command buffer after view 240
    auto* pd = new PassData();
    pd->tech = im->tech;
    pd->color = in->color;
    pd->depth = in->depth;
    pd->motion = bgfx::getTexture(g.mv).idx;
    pd->output = g.out.idx;
    pd->rw = rw;
    pd->rh = rh;
    pd->ow = ow;
    pd->oh = oh;
    pd->jx = in->jitter_x;
    pd->jy = in->jitter_y;
    pd->reset = im->reset_next || (in->flags & NUE_UPSCALE_RESET_HISTORY) != 0;
    if (NUE_FAILED(nue_gfx_schedule_native_pass(im->gfx, kViewMotion, native_pass, pd))) {
        delete pd;
        return nuei::fail(NUE_ERR_UNSUPPORTED, "ANF: the gfx module cannot run a native Vulkan pass here");
    }
    im->reset_next = false;
    // ANF's output -> the caller's target at output_x / output_y (1:1, point sampled)
    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
    }
    const float params[12] = {float(ow), float(oh), 1.0f / float(ow), 1.0f / float(oh), float(ow), float(oh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setUniform(g.u_params, params, 3);
    bgfx::setTexture(0, g.s_color, g.out, kPointClamp);
    draw(g, kViewCopy, "nue anf copy", target, uint16_t(in->output_x), uint16_t(in->output_y), ow, oh, g.copy);
    if (bgfx::isValid(target)) bgfx::destroy(target);
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result anf_stats(void* impl, nue_upscale_stats* out) {
    out->frames_rendered = static_cast<Impl*>(impl)->frames;
    return NUE_OK;
}

}  // namespace

// Registers the gfx pre-device hook that sets ANF up before a Vulkan device is created (called once by nue_upscale_builtin_providers). Elsewhere: nothing.
void anf_register_pre_device_hook() {
#if NUE_ANF_ENABLED
    nue_gfx_add_pre_device_hook(pre_device, nullptr);
#endif
}

extern const nue_upscaler_ops kAnf;
const nue_upscaler_ops kAnf = {sizeof(nue_upscaler_ops), NUE_UPSCALER_ANF, "Adreno Neural Fusion", anf_probe, anf_create, anf_destroy, anf_configure,
                               anf_dispatch, anf_stats, anf_quality_scale};

}  // namespace nueup
