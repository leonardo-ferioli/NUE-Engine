// xess_d3d12_check: does XeSS-SR compute correctly on THIS GPU and driver? A minimal Direct3D 12 program, without bgfx or NUE: its own device, a flat grey
// colour (128/255), constant depth, zero motion, XeSS-SR run for N frames with the Halton (2,3) - 0.5 jitter NUE uses, the output read back and every pixel
// compared with the input grey. A correct XeSS gives "bad 0.0000". Written for src/upscale/xess (README "XeSS"): on an AMD Radeon Vega 8 (Renoir) it gives
// bad 0.1997 at 2x, the same as through NUE, while WARP gives 0.0000. Works with XeSS 1.1 to 3.0 (build it against the headers of the DLL's own SDK; 1.1 needs
// igxess.dll / XeFX*.dll next to libxess.dll). Pass the DLL as a full path with backslashes (its dependencies are looked up next to it).
//
// Build (Windows x64, clang or MSVC; the XeSS headers are NUE's copy, MIT):
//   clang++ -std=c++17 -O1 -I src/upscale/xess/inc tools/upscale/xess_d3d12_check.cpp -o xess_d3d12_check.exe -ld3d12 -ldxgi
// Run:
//   xess_d3d12_check.exe src/upscale/runtimes/xess/win-x64/libxess.dll 2 1 rgba8 same 1 1
//   arguments: <libxess.dll> <scale: 1 | 1.3 | 1.5 | 1.7 | 2 | 3> <frames> <colour: rgba8 | rgba16f> <output: same | rgba16f> <jitter sign: 1 | -1 | 0>
//              <legacy scale factors: 0 | 1>
//   environment: XR_WARP=1 runs on WARP (Microsoft's software D3D12 renderer: slow, no GPU driver involved); XR_DEBUG=1 enables the D3D12 debug layer and
//   GPU-based validation when the Windows "Graphics Tools" optional feature is installed.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "xess_d3d12.h"

#define CHECKHR(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { std::printf("FAILED 0x%08lx: %s (line %d)\n", (unsigned long)hr_, #x, __LINE__); std::exit(1); } } while (0)

static float halton(uint32_t i, uint32_t b) { float f = 1, r = 0; while (i > 0) { f /= float(b); r += f * float(i % b); i /= b; } return r; }

static uint16_t half_of(float f) {
    uint32_t x; std::memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u; const int32_t e = int32_t((x >> 23) & 0xFF) - 127 + 15; const uint32_t m = (x & 0x7FFFFF) >> 13;
    if (f == 0.0f) return uint16_t(sign);
    return uint16_t(sign | (uint32_t(e) << 10) | m);
}
static float float_of_half(uint16_t h) {
    const uint32_t s = uint32_t(h & 0x8000) << 16, e = (h >> 10) & 0x1F, m = h & 0x3FF; float f;
    if (e == 0) f = std::ldexp(float(m), -24); else if (e == 31) f = m ? NAN : INFINITY; else { uint32_t x = ((e - 15 + 127) << 23) | (m << 13); std::memcpy(&f, &x, 4); }
    return s ? -f : f;
}

struct Ctx {
    ID3D12Device* dev = nullptr; ID3D12CommandQueue* q = nullptr; ID3D12CommandAllocator* alloc = nullptr; ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12Fence* fence = nullptr; UINT64 fv = 0; HANDLE ev = nullptr;
    void wait() { CHECKHR(q->Signal(fence, ++fv)); if (fence->GetCompletedValue() < fv) { fence->SetEventOnCompletion(fv, ev); WaitForSingleObject(ev, INFINITE); } }
    void submit() { CHECKHR(cl->Close()); ID3D12CommandList* l[] = {cl}; q->ExecuteCommandLists(1, l); wait(); CHECKHR(alloc->Reset()); CHECKHR(cl->Reset(alloc, nullptr)); }
};

static ID3D12Resource* make_tex(Ctx& c, int w, int h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = UINT64(w); d.Height = UINT(h); d.DepthOrArraySize = 1; d.MipLevels = 1;
    d.Format = f; d.SampleDesc.Count = 1; d.Flags = flags;
    ID3D12Resource* r = nullptr; CHECKHR(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r))); return r;
}

static ID3D12Resource* make_buf(Ctx& c, UINT64 size, D3D12_HEAP_TYPE t, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = t;
    D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = size; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* r = nullptr; CHECKHR(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r))); return r;
}

static void upload(Ctx& c, ID3D12Resource* tex, const void* data, int w, int h, int bpp) {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 rowsize, total; D3D12_RESOURCE_DESC d = tex->GetDesc();
    c.dev->GetCopyableFootprints(&d, 0, 1, 0, &fp, &rows, &rowsize, &total);
    ID3D12Resource* up = make_buf(c, total, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
    uint8_t* p = nullptr; CHECKHR(up->Map(0, nullptr, (void**)&p));
    for (int y = 0; y < h; ++y) std::memcpy(p + fp.Offset + size_t(y) * fp.Footprint.RowPitch, (const uint8_t*)data + size_t(y) * w * bpp, size_t(w) * bpp);
    up->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION dst = {}; dst.pResource = tex; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src = {}; src.pResource = up; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; src.PlacedFootprint = fp;
    c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = tex; b.Transition.Subresource = 0;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    c.cl->ResourceBarrier(1, &b);
    c.submit(); up->Release();
}

int main(int argc, char** argv) {
    if (argc < 8) { std::printf("usage: xess_repro <libxess.dll> <scale> <frames> <rgba8|rgba16f> <same|rgba16f> <jsign> <legacy>\n"); return 2; }
    const float scale = float(std::atof(argv[2])); const int frames = std::atoi(argv[3]);
    const bool c16 = std::strcmp(argv[4], "rgba16f") == 0; const bool out_same = std::strcmp(argv[5], "same") == 0;
    const float jsign = float(std::atof(argv[6])); const bool legacy = std::atoi(argv[7]) != 0;
    const int ow = 1920, oh = 1080, rw = int(std::lround(ow / scale)), rh = int(std::lround(oh / scale));
    HMODULE dll = LoadLibraryExA(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); if (!dll) { std::printf("cannot load %s (error %lu; give a full path with backslashes)\n", argv[1], GetLastError()); return 1; }
    {   // which file was really loaded, and the version it reports
        char path[MAX_PATH] = {}; GetModuleFileNameA(dll, path, MAX_PATH);
        auto GetVersion = (decltype(&xessGetVersion))GetProcAddress(dll, "xessGetVersion");
        xess_version_t ver = {}; if (GetVersion) GetVersion(&ver);
        std::printf("loaded %s, xessGetVersion %u.%u.%u\n", path, unsigned(ver.major), unsigned(ver.minor), unsigned(ver.patch));
    }
    auto CreateContext = (decltype(&xessD3D12CreateContext))GetProcAddress(dll, "xessD3D12CreateContext");
    auto Init = (decltype(&xessD3D12Init))GetProcAddress(dll, "xessD3D12Init");
    auto Execute = (decltype(&xessD3D12Execute))GetProcAddress(dll, "xessD3D12Execute");
    using PfnLegacy = xess_result_t (*)(xess_context_handle_t, bool);   // xessForceLegacyScaleFactors: XeSS 1.3 and later only
    auto Legacy = (PfnLegacy)GetProcAddress(dll, "xessForceLegacyScaleFactors");
    auto Destroy = (decltype(&xessDestroyContext))GetProcAddress(dll, "xessDestroyContext");
    auto GetInputRes = (decltype(&xessGetInputResolution))GetProcAddress(dll, "xessGetInputResolution");

    Ctx c;
    const bool dbg = std::getenv("XR_DEBUG") != nullptr;
    if (dbg) {
        ID3D12Debug* d0 = nullptr;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&d0)))) {
            d0->EnableDebugLayer();
            ID3D12Debug1* d1 = nullptr;
            if (SUCCEEDED(d0->QueryInterface(IID_PPV_ARGS(&d1)))) { d1->SetEnableGPUBasedValidation(TRUE); std::printf("debug layer + GPU-based validation on\n"); }
            else std::printf("debug layer on\n");
        } else std::printf("debug layer NOT available (Graphics Tools not installed?)\n");
    }
    IDXGIFactory6* fac = nullptr; CHECKHR(CreateDXGIFactory2(0, IID_PPV_ARGS(&fac)));
    IDXGIAdapter1* ad = nullptr;
    if (std::getenv("XR_WARP")) CHECKHR(fac->EnumWarpAdapter(IID_PPV_ARGS(&ad)));
    else CHECKHR(fac->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&ad)));
    DXGI_ADAPTER_DESC1 ad_desc; ad->GetDesc1(&ad_desc); std::printf("adapter %ls vendor 0x%04x device 0x%04x\n", ad_desc.Description, ad_desc.VendorId, ad_desc.DeviceId);
    CHECKHR(D3D12CreateDevice(ad, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&c.dev)));
    D3D12_FEATURE_DATA_SHADER_MODEL sm = {D3D_SHADER_MODEL_6_6}; c.dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm));
    D3D12_FEATURE_DATA_D3D12_OPTIONS4 o4 = {}; c.dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS4, &o4, sizeof(o4));
    D3D12_FEATURE_DATA_D3D12_OPTIONS1 o1 = {}; c.dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &o1, sizeof(o1));
    std::printf("highest shader model 0x%x, native 16-bit ops %d, wave ops %d, wave lanes %u..%u\n", sm.HighestShaderModel, o4.Native16BitShaderOpsSupported, o1.WaveOps, o1.WaveLaneCountMin, o1.WaveLaneCountMax);
    D3D12_COMMAND_QUEUE_DESC qd = {}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT; CHECKHR(c.dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&c.q)));
    CHECKHR(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&c.alloc)));
    CHECKHR(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc, nullptr, IID_PPV_ARGS(&c.cl)));
    CHECKHR(c.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence))); c.ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);

    const DXGI_FORMAT cf = c16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
    const DXGI_FORMAT of = out_same ? cf : DXGI_FORMAT_R16G16B16A16_FLOAT;
    ID3D12Resource* color = make_tex(c, rw, rh, cf, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource* depth = make_tex(c, rw, rh, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource* vel = make_tex(c, rw, rh, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource* out = make_tex(c, ow, oh, of, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (c16) { std::vector<uint16_t> px(size_t(rw) * rh * 4); for (size_t i = 0; i < px.size(); ++i) px[i] = half_of((i % 4) == 3 ? 1.0f : 128.0f / 255.0f); upload(c, color, px.data(), rw, rh, 8); }
    else { std::vector<uint8_t> px(size_t(rw) * rh * 4, 128); upload(c, color, px.data(), rw, rh, 4); }
    { std::vector<float> z(size_t(rw) * rh, 0.5f); upload(c, depth, z.data(), rw, rh, 4); }
    { std::vector<uint16_t> m(size_t(rw) * rh * 2, 0); upload(c, vel, m.data(), rw, rh, 4); }

    xess_context_handle_t ctx = nullptr;
    xess_result_t r = CreateContext(c.dev, &ctx); std::printf("create %d\n", int(r)); if (r != XESS_RESULT_SUCCESS) return 1;
    if (legacy && Legacy) Legacy(ctx, true);   // absent before XeSS 1.3
    xess_d3d12_init_params_t ip = {}; ip.outputResolution.x = ow; ip.outputResolution.y = oh;
    // xess_quality_settings_t values (stable since XeSS 1.0; AA = 106 exists from 1.3): 100 ultra performance, 101 performance, 102 balanced, 103 quality,
    // 104 ultra quality
    ip.qualitySetting = xess_quality_settings_t(scale > 2.5f ? 100 : scale > 1.85f ? 101 : scale > 1.6f ? 102 : scale > 1.4f ? 103 : scale > 1.15f ? 104 : 106);
    ip.initFlags = c16 ? XESS_INIT_FLAG_NONE : XESS_INIT_FLAG_LDR_INPUT_COLOR;
    r = Init(ctx, &ip); std::printf("init %d\n", int(r)); if (r != XESS_RESULT_SUCCESS) return 1;
    xess_2d_t inres = {}; xess_2d_t outres = {uint32_t(ow), uint32_t(oh)};
    if (GetInputRes) { GetInputRes(ctx, &outres, ip.qualitySetting, &inres); std::printf("xess optimal input %ux%u, we give %dx%d\n", inres.x, inres.y, rw, rh); }
    for (int f = 0; f < frames; ++f) {
        xess_d3d12_execute_params_t ex = {};
        ex.pColorTexture = color; ex.pDepthTexture = depth; ex.pVelocityTexture = vel; ex.pOutputTexture = out;
        ex.jitterOffsetX = jsign * (halton(uint32_t(f % 32) + 1, 2) - 0.5f); ex.jitterOffsetY = jsign * (halton(uint32_t(f % 32) + 1, 3) - 0.5f);
        ex.exposureScale = 1.0f; ex.resetHistory = f == 0; ex.inputWidth = uint32_t(rw); ex.inputHeight = uint32_t(rh);
        r = Execute(ctx, c.cl, &ex); if (r != XESS_RESULT_SUCCESS) { std::printf("execute %d\n", int(r)); return 1; }
        c.submit();
    }
    // read back
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 rowsize, total; D3D12_RESOURCE_DESC od = out->GetDesc();
    c.dev->GetCopyableFootprints(&od, 0, 1, 0, &fp, &rows, &rowsize, &total);
    ID3D12Resource* rb = make_buf(c, total, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = out; b.Transition.Subresource = 0;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; c.cl->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION dst = {}; dst.pResource = rb; dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src = {}; src.pResource = out; src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr); c.submit();
    uint8_t* p = nullptr; CHECKHR(rb->Map(0, nullptr, (void**)&p));
    int bad = 0, nan = 0; double sum = 0;
    for (int y = 0; y < oh; ++y) for (int x = 0; x < ow; ++x) {
        const uint8_t* row = p + fp.Offset + size_t(y) * fp.Footprint.RowPitch;
        float v;
        if (of == DXGI_FORMAT_R16G16B16A16_FLOAT) { uint16_t h; std::memcpy(&h, row + size_t(x) * 8, 2); v = float_of_half(h); } else v = row[size_t(x) * 4] / 255.0f;
        if (std::isnan(v)) { ++nan; ++bad; continue; }
        sum += v; if (std::fabs(v - 128.0f / 255.0f) > 2.5f / 255.0f) ++bad;
    }
    std::printf("RESULT scale %.2f frames %d colour %s out %s jitter %.0f legacy %d: bad %.4f (NaN %d), mean %.4f\n", double(scale), frames, argv[4], out_same ? "same" : "rgba16f",
                double(jsign), int(legacy), double(bad) / (ow * oh), nan, sum / (ow * oh - nan));
    if (dbg) {
        ID3D12InfoQueue* iq = nullptr;
        if (SUCCEEDED(c.dev->QueryInterface(IID_PPV_ARGS(&iq)))) {
            const UINT64 n = iq->GetNumStoredMessages(); std::printf("debug messages: %llu\n", (unsigned long long)n);
            for (UINT64 i = 0; i < n && i < 40; ++i) {
                SIZE_T len = 0; iq->GetMessage(i, nullptr, &len); std::vector<char> buf(len); auto* m = (D3D12_MESSAGE*)buf.data(); iq->GetMessage(i, m, &len);
                std::printf("  [sev %d id %d] %.*s\n", int(m->Severity), int(m->ID), int(m->DescriptionByteLength), m->pDescription);
            }
        }
    }
    Destroy(ctx);
    return 0;
}
