// CPU reference of the built-in spatial upscalers (BILINEAR, BICUBIC, LANCZOS, CAS, FSR1 = EASU + RCAS, NIS). Header only.
//
// What it is for: the shaders in src/upscale/shaders/*.sc compute exactly this math, one output pixel per fragment, so the tests can check pixels without a
// GPU and a GPU test can compare a real dispatch against it. It is not used at run time.
//
// Conventions (the same in the shaders):
//   * images are RGBA float, row 0 is the top row; channel values 0..1 for SDR;
//   * output pixel (x, y) samples the source at sx = (x + 0.5) * src_w / dst_w - 0.5 (texel centres at integers), same for y;
//   * reads outside the image clamp to the edge texel (clamp-to-edge sampler).
//
// Third-party algorithms (their MIT notices are in src/upscale/THIRD_PARTY_NOTICES.md and in the shader files):
//   * CAS, EASU, RCAS: AMD FidelityFX Contrast Adaptive Sharpening and FidelityFX Super Resolution 1.0, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT.
//     Ported from the published ffx_cas.h / ffx_fsr1.h formulas in full precision (no approximate reciprocals), so values differ from the FidelityFX
//     shaders in the last bits.
//   * NIS: NVIDIA Image Scaling SDK v1.0.3 (NIS_Scaler.h, NIS_Config.h), Copyright (c) 2022 NVIDIA CORPORATION & AFFILIATES, MIT. SDR path only (no HDR
//     modes); the coefficient tables are NIS's coef_scale / coef_usm (fp32), see nis_coefficients.h.
#ifndef NUE_UPSCALE_REFERENCE_H
#define NUE_UPSCALE_REFERENCE_H

#include "nis_coefficients.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nueup {
namespace ref {

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};
inline Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
inline Rgb operator-(Rgb a, Rgb b) { return {a.r - b.r, a.g - b.g, a.b - b.b}; }
inline Rgb operator*(Rgb a, float s) { return {a.r * s, a.g * s, a.b * s}; }
inline Rgb operator*(Rgb a, Rgb b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
inline Rgb rgb_min(Rgb a, Rgb b) { return {std::min(a.r, b.r), std::min(a.g, b.g), std::min(a.b, b.b)}; }
inline Rgb rgb_max(Rgb a, Rgb b) { return {std::max(a.r, b.r), std::max(a.g, b.g), std::max(a.b, b.b)}; }
inline Rgb rgb_clamp(Rgb a, float lo, float hi) {
    return {std::min(std::max(a.r, lo), hi), std::min(std::max(a.g, lo), hi), std::min(std::max(a.b, lo), hi)};
}
inline float saturate(float v) { return std::min(std::max(v, 0.0f), 1.0f); }

struct Image {
    int w = 0, h = 0;
    std::vector<float> px;   // RGBA, w * h * 4
    Image() = default;
    Image(int width, int height) : w(width), h(height), px(size_t(width) * size_t(height) * 4u, 0.0f) {}
    Rgb get(int x, int y) const {   // clamp to edge
        x = std::min(std::max(x, 0), w - 1);
        y = std::min(std::max(y, 0), h - 1);
        const float* p = &px[(size_t(y) * size_t(w) + size_t(x)) * 4u];
        return {p[0], p[1], p[2]};
    }
    void set(int x, int y, Rgb c) {
        float* p = &px[(size_t(y) * size_t(w) + size_t(x)) * 4u];
        p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 1.0f;
    }
};

// The hardware bilinear filter (full precision), position in source texels (texel centres at integers).
inline Rgb bilinear_at(const Image& s, float sx, float sy) {
    const float fx = std::floor(sx), fy = std::floor(sy);
    const float ax = sx - fx, ay = sy - fy;
    const int x = int(fx), y = int(fy);
    const Rgb top = s.get(x, y) * (1.0f - ax) + s.get(x + 1, y) * ax;
    const Rgb bot = s.get(x, y + 1) * (1.0f - ax) + s.get(x + 1, y + 1) * ax;
    return top * (1.0f - ay) + bot * ay;
}

// (x + 0.5) * scale - 0.5 with scale = src / dst divided first (the shaders get the same float scale as a uniform).
inline float src_pos(int dst, int dst_size, int src_size) { return (float(dst) + 0.5f) * (float(src_size) / float(dst_size)) - 0.5f; }

// ---- BILINEAR
inline Image bilinear(const Image& s, int dw, int dh) {
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) d.set(x, y, bilinear_at(s, src_pos(x, dw, s.w), src_pos(y, dh, s.h)));
    return d;
}

// ---- BICUBIC (Catmull-Rom, B = 0, C = 0.5), 4x4 taps. `max_value` is the clamp (1 for SDR).
inline void catmull_rom(float f, float w[4]) {
    w[0] = f * (-0.5f + f * (1.0f - 0.5f * f));
    w[1] = 1.0f + f * f * (-2.5f + 1.5f * f);
    w[2] = f * (0.5f + f * (2.0f - 1.5f * f));
    w[3] = f * f * (-0.5f + 0.5f * f);
}
inline Image bicubic(const Image& s, int dw, int dh, float max_value = 1.0f) {
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) {
            const float sx = src_pos(x, dw, s.w), sy = src_pos(y, dh, s.h);
            const float bx = std::floor(sx), by = std::floor(sy);
            float wx[4], wy[4];
            catmull_rom(sx - bx, wx);
            catmull_rom(sy - by, wy);
            Rgb c;
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) c = c + s.get(int(bx) - 1 + i, int(by) - 1 + j) * (wx[i] * wy[j]);
            d.set(x, y, rgb_clamp(c, 0.0f, max_value));
        }
    return d;
}

// ---- LANCZOS (a = 3), 6x6 taps, weights renormalised.
inline float lanczos3(float x) {
    const float ax = std::fabs(x);
    if (ax < 1e-5f) return 1.0f;
    if (ax >= 3.0f) return 0.0f;
    const float px = 3.14159265f * ax;
    return 3.0f * std::sin(px) * std::sin(px / 3.0f) / (px * px);
}
inline Image lanczos(const Image& s, int dw, int dh, float max_value = 1.0f) {
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) {
            const float sx = src_pos(x, dw, s.w), sy = src_pos(y, dh, s.h);
            const float bx = std::floor(sx), by = std::floor(sy);
            const float frx = sx - bx, fry = sy - by;
            Rgb acc;
            float wsum = 0.0f;
            for (int j = -2; j <= 3; ++j) {
                const float wy = lanczos3(float(j) - fry);
                for (int i = -2; i <= 3; ++i) {
                    const float w = lanczos3(float(i) - frx) * wy;
                    acc = acc + s.get(int(bx) + i, int(by) + j) * w;
                    wsum += w;
                }
            }
            d.set(x, y, rgb_clamp(acc * (1.0f / wsum), 0.0f, max_value));
        }
    return d;
}

// ---- CAS (FidelityFX CAS, no-scaling path: render size == output size). sharpness 0..1.
inline Rgb cas_pixel(const Image& s, int x, int y, float sharpness) {
    const Rgb a = s.get(x - 1, y - 1), b = s.get(x, y - 1), c = s.get(x + 1, y - 1);
    const Rgb d = s.get(x - 1, y), e = s.get(x, y), f = s.get(x + 1, y);
    const Rgb g = s.get(x - 1, y + 1), h = s.get(x, y + 1), i = s.get(x + 1, y + 1);
    Rgb mn = rgb_min(rgb_min(rgb_min(d, e), rgb_min(f, b)), h);
    const Rgb mn2 = rgb_min(rgb_min(rgb_min(mn, a), rgb_min(c, g)), i);
    mn = mn + mn2;
    Rgb mx = rgb_max(rgb_max(rgb_max(d, e), rgb_max(f, b)), h);
    const Rgb mx2 = rgb_max(rgb_max(rgb_max(mx, a), rgb_max(c, g)), i);
    mx = mx + mx2;
    const float peak = -1.0f / (8.0f + (5.0f - 8.0f) * saturate(sharpness));
    auto chan = [&](float mnc, float mxc, float bc, float dc, float fc, float hc, float ec) {
        float amp = saturate(std::min(mnc, 2.0f - mxc) / std::max(mxc, 1e-4f));
        amp = std::sqrt(amp);
        const float w = amp * peak;
        const float rcpw = 1.0f / (1.0f + 4.0f * w);
        return saturate((bc * w + dc * w + fc * w + hc * w + ec) * rcpw);
    };
    return {chan(mn.r, mx.r, b.r, d.r, f.r, h.r, e.r), chan(mn.g, mx.g, b.g, d.g, f.g, h.g, e.g), chan(mn.b, mx.b, b.b, d.b, f.b, h.b, e.b)};
}
inline Image cas(const Image& s, float sharpness) {
    Image d(s.w, s.h);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) d.set(x, y, cas_pixel(s, x, y, sharpness));
    return d;
}

// ---- FSR 1: EASU (edge adaptive spatial upsampling) then RCAS (robust contrast adaptive sharpening).
inline float fsr_luma(Rgb c) { return c.b * 0.5f + (c.r * 0.5f + c.g); }

inline void easu_set(float& dirx, float& diry, float& len, float ppx, float ppy, int quad, float lA, float lB, float lC, float lD, float lE) {
    float w = 0.0f;
    if (quad == 0) w = (1.0f - ppx) * (1.0f - ppy);
    if (quad == 1) w = ppx * (1.0f - ppy);
    if (quad == 2) w = (1.0f - ppx) * ppy;
    if (quad == 3) w = ppx * ppy;
    const float dc = lD - lC, cb = lC - lB;
    float lenX = 1.0f / std::max(std::max(std::fabs(dc), std::fabs(cb)), 1e-6f);
    const float dirX = lD - lB;
    dirx += dirX * w;
    lenX = saturate(std::fabs(dirX) * lenX);
    lenX *= lenX;
    len += lenX * w;
    const float ec = lE - lC, ca = lC - lA;
    float lenY = 1.0f / std::max(std::max(std::fabs(ec), std::fabs(ca)), 1e-6f);
    const float dirY = lE - lA;
    diry += dirY * w;
    lenY = saturate(std::fabs(dirY) * lenY);
    lenY *= lenY;
    len += lenY * w;
}

inline void easu_tap(Rgb& aC, float& aW, float offx, float offy, float dirx, float diry, float len2x, float len2y, float lob, float clp, Rgb c) {
    float vx = offx * dirx + offy * diry;
    float vy = offx * (-diry) + offy * dirx;
    vx *= len2x;
    vy *= len2y;
    const float d2 = std::min(vx * vx + vy * vy, clp);
    float wB = 2.0f / 5.0f * d2 - 1.0f;
    float wA = lob * d2 - 1.0f;
    wB *= wB;
    wA *= wA;
    wB = 25.0f / 16.0f * wB - (25.0f / 16.0f - 1.0f);
    const float w = wB * wA;
    aC = aC + c * w;
    aW += w;
}

inline Rgb easu_pixel(const Image& s, float sx, float sy) {
    const float fpx = std::floor(sx), fpy = std::floor(sy);
    const float ppx = sx - fpx, ppy = sy - fpy;
    const int x = int(fpx), y = int(fpy);
    //    b c
    //  e f g h
    //  i j k l
    //    n o
    const Rgb bC = s.get(x, y - 1), cC = s.get(x + 1, y - 1);
    const Rgb eC = s.get(x - 1, y), fC = s.get(x, y), gC = s.get(x + 1, y), hC = s.get(x + 2, y);
    const Rgb iC = s.get(x - 1, y + 1), jC = s.get(x, y + 1), kC = s.get(x + 1, y + 1), lC = s.get(x + 2, y + 1);
    const Rgb nC = s.get(x, y + 2), oC = s.get(x + 1, y + 2);
    const float bL = fsr_luma(bC), cL = fsr_luma(cC), eL = fsr_luma(eC), fL = fsr_luma(fC), gL = fsr_luma(gC), hL = fsr_luma(hC);
    const float iL = fsr_luma(iC), jL = fsr_luma(jC), kL = fsr_luma(kC), lL = fsr_luma(lC), nL = fsr_luma(nC), oL = fsr_luma(oC);

    float dirx = 0.0f, diry = 0.0f, len = 0.0f;
    easu_set(dirx, diry, len, ppx, ppy, 0, bL, eL, fL, gL, jL);
    easu_set(dirx, diry, len, ppx, ppy, 1, cL, fL, gL, hL, kL);
    easu_set(dirx, diry, len, ppx, ppy, 2, fL, iL, jL, kL, nL);
    easu_set(dirx, diry, len, ppx, ppy, 3, gL, jL, kL, lL, oL);

    float dirR = dirx * dirx + diry * diry;
    const bool zro = dirR < (1.0f / 32768.0f);
    dirR = 1.0f / std::sqrt(std::max(dirR, 1e-9f));
    dirR = zro ? 1.0f : dirR;
    dirx = zro ? 1.0f : dirx;
    dirx *= dirR;
    diry *= dirR;

    len = len * 0.5f;
    len *= len;
    const float stretch = (dirx * dirx + diry * diry) / std::max(std::max(std::fabs(dirx), std::fabs(diry)), 1e-6f);
    const float len2x = 1.0f + (stretch - 1.0f) * len, len2y = 1.0f - 0.5f * len;
    const float lob = 0.5f + ((1.0f / 4.0f - 0.04f) - 0.5f) * len;
    const float clp = 1.0f / lob;

    Rgb aC;
    float aW = 0.0f;
    easu_tap(aC, aW, 0.0f - ppx, -1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, bC);
    easu_tap(aC, aW, 1.0f - ppx, -1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, cC);
    easu_tap(aC, aW, -1.0f - ppx, 1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, iC);
    easu_tap(aC, aW, 0.0f - ppx, 1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, jC);
    easu_tap(aC, aW, 0.0f - ppx, 0.0f - ppy, dirx, diry, len2x, len2y, lob, clp, fC);
    easu_tap(aC, aW, -1.0f - ppx, 0.0f - ppy, dirx, diry, len2x, len2y, lob, clp, eC);
    easu_tap(aC, aW, 1.0f - ppx, 1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, kC);
    easu_tap(aC, aW, 2.0f - ppx, 1.0f - ppy, dirx, diry, len2x, len2y, lob, clp, lC);
    easu_tap(aC, aW, 2.0f - ppx, 0.0f - ppy, dirx, diry, len2x, len2y, lob, clp, hC);
    easu_tap(aC, aW, 1.0f - ppx, 0.0f - ppy, dirx, diry, len2x, len2y, lob, clp, gC);
    easu_tap(aC, aW, 1.0f - ppx, 2.0f - ppy, dirx, diry, len2x, len2y, lob, clp, oC);
    easu_tap(aC, aW, 0.0f - ppx, 2.0f - ppy, dirx, diry, len2x, len2y, lob, clp, nC);

    const Rgb min4 = rgb_min(rgb_min(fC, gC), rgb_min(jC, kC));
    const Rgb max4 = rgb_max(rgb_max(fC, gC), rgb_max(jC, kC));
    return rgb_min(max4, rgb_max(min4, aC * (1.0f / aW)));
}

inline Image easu(const Image& s, int dw, int dh) {
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) d.set(x, y, easu_pixel(s, src_pos(x, dw, s.w), src_pos(y, dh, s.h)));
    return d;
}

// RCAS strength: FidelityFX takes "stops" (0 = sharpest, each stop halves); the API's sharpness 0..1 maps to 2 * (1 - sharpness) stops.
inline float rcas_strength_from_sharpness(float sharpness) { return std::exp2(-2.0f * (1.0f - saturate(sharpness))); }
constexpr float kRcasLimit = 0.25f - 1.0f / 16.0f;

inline Rgb rcas_pixel(const Image& s, int x, int y, float strength) {
    const Rgb b = s.get(x, y - 1), d = s.get(x - 1, y), e = s.get(x, y), f = s.get(x + 1, y), h = s.get(x, y + 1);
    const float bL = fsr_luma(b), dL = fsr_luma(d), eL = fsr_luma(e), fL = fsr_luma(f), hL = fsr_luma(h);
    const Rgb mn4 = rgb_min(rgb_min(rgb_min(b, d), f), h);
    const Rgb mx4 = rgb_max(rgb_max(rgb_max(b, d), f), h);
    // ffx_fsr1.h FsrRcasF: hitMin = min(mn4, e) / (4 * mx4), hitMax = (1 - max(mx4, e)) / (4 * mn4 - 4). The divisions are guarded (FidelityFX relies on its
    // approximate reciprocal of 0); the guard only matters when mx4 = 0 or mn4 = 1, where the lobe is clamped to [-limit, 0] anyway.
    auto lobe_of = [](float mn, float mx, float e) {
        const float hitMin = std::min(mn, e) / (4.0f * std::max(mx, 1e-5f));
        const float hitMax = (1.0f - std::max(mx, e)) / std::min(4.0f * mn - 4.0f, -1e-5f);
        return std::max(-hitMin, hitMax);
    };
    const float lobeRGB = std::max(std::max(lobe_of(mn4.r, mx4.r, e.r), lobe_of(mn4.g, mx4.g, e.g)), lobe_of(mn4.b, mx4.b, e.b));
    float lobe = std::max(-kRcasLimit, std::min(lobeRGB, 0.0f)) * strength;
    float nz = 0.25f * (bL + dL + fL + hL) - eL;
    const float range = std::max(std::max(std::max(bL, dL), std::max(eL, fL)), hL) - std::min(std::min(std::min(bL, dL), std::min(eL, fL)), hL);
    nz = saturate(std::fabs(nz) / std::max(range, 1e-5f));
    nz = -0.5f * nz + 1.0f;
    lobe *= nz;
    const float rcpL = 1.0f / (4.0f * lobe + 1.0f);
    return rgb_clamp((b + d + h + f) * lobe * rcpL + e * rcpL, 0.0f, 1.0f);
}

inline Image rcas(const Image& s, float strength) {
    Image d(s.w, s.h);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) d.set(x, y, rcas_pixel(s, x, y, strength));
    return d;
}

inline Image fsr1(const Image& s, int dw, int dh, float sharpness) { return rcas(easu(s, dw, dh), rcas_strength_from_sharpness(sharpness)); }

// ---- SGSR 1 (Qualcomm Snapdragon Game Super Resolution 1, the original sgsr1_shader_mobile.frag, mode 1 RGBA; BSD-3-Clause, src/upscale/THIRD_PARTY_NOTICES.md).
// edge_sharpness = 1 + sharpness (1..2). Mirrors shaders/fs_sgsr1.sc.
constexpr float kSgsrEdgeThreshold = 8.0f / 255.0f;
inline float sgsr_fast_lanczos2(float x) {
    float wA = x - 4.0f;
    const float wB = x * wA - wA;
    wA *= wA;
    return wB * wA;
}
inline Rgb sgsr1_pixel(const Image& s, float sx, float sy, float edge_sharpness) {
    Rgb pix = bilinear_at(s, sx, sy);
    // textureGather(green) at texel corner (cx, cy): x = (cx-1, cy), y = (cx, cy), z = (cx, cy-1), w = (cx-1, cy-1)
    auto gather = [&](int cx, int cy, float g[4]) {
        g[0] = s.get(cx - 1, cy).g;
        g[1] = s.get(cx, cy).g;
        g[2] = s.get(cx, cy - 1).g;
        g[3] = s.get(cx - 1, cy - 1).g;
    };
    const float icx = sx, icy = sy + 1.0f;
    const float px = std::floor(icx), py = std::floor(icy);
    const float plx = icx - px, ply = icy - py;
    const int cx = int(px), cy = int(py);
    float left[4], right[4], up[4], down[4], ud[4];
    gather(cx, cy, left);
    const float edgeVote = std::fabs(left[2] - left[1]) + std::fabs(pix.g - left[1]) + std::fabs(pix.g - left[2]);
    if (edgeVote <= kSgsrEdgeThreshold) return pix;
    gather(cx + 2, cy, right);
    gather(cx + 1, cy - 1, up);
    gather(cx + 1, cy + 1, down);
    ud[0] = up[3];
    ud[1] = up[2];
    ud[2] = down[1];
    ud[3] = down[0];
    const float mean = (left[1] + left[2] + right[0] + right[3]) * 0.25f;
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i) {
        left[i] -= mean;
        right[i] -= mean;
        ud[i] -= mean;
        sum += std::fabs(left[i]) + std::fabs(right[i]) + std::fabs(ud[i]);
    }
    const float pw = pix.g - mean;
    const float stdv = 2.181818f / sum;
    float aw = 0.0f, ay = 0.0f;
    auto add = [&](float dx, float dy, float c) {
        const float x = (dx * dx + dy * dy) * 0.55f + saturate(std::fabs(c) * stdv);
        const float w = sgsr_fast_lanczos2(x);
        aw += w;
        ay += w * c;
    };
    add(plx, ply + 1.0f, ud[0]);
    add(plx - 1.0f, ply + 1.0f, ud[1]);
    add(plx - 1.0f, ply - 2.0f, ud[2]);
    add(plx, ply - 2.0f, ud[3]);
    add(plx + 1.0f, ply - 1.0f, left[0]);
    add(plx, ply - 1.0f, left[1]);
    add(plx, ply, left[2]);
    add(plx + 1.0f, ply, left[3]);
    add(plx - 1.0f, ply - 1.0f, right[0]);
    add(plx - 2.0f, ply - 1.0f, right[1]);
    add(plx - 2.0f, ply, right[2]);
    add(plx - 1.0f, ply, right[3]);
    const float max4 = std::max(std::max(left[1], left[2]), std::max(right[0], right[3]));
    const float min4 = std::min(std::min(left[1], left[2]), std::min(right[0], right[3]));
    const float finalY = std::min(std::max(edge_sharpness * (ay / aw), min4), max4);
    const float deltaY = std::min(std::max(finalY - pw, -23.0f / 255.0f), 23.0f / 255.0f);   // smooth high contrast input
    return {saturate(pix.r + deltaY), saturate(pix.g + deltaY), saturate(pix.b + deltaY)};
}
inline Image sgsr1(const Image& s, int dw, int dh, float sharpness) {
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) d.set(x, y, sgsr1_pixel(s, src_pos(x, dw, s.w), src_pos(y, dh, s.h), 1.0f + saturate(sharpness)));
    return d;
}

// ---- NIS (NVIDIA Image Scaling v1.0.3, NVScaler, SDR). Scale must be 1x..2x per axis (NIS's own limit).
struct NisConfig {
    float detectRatio, detectThres, minContrastRatio, ratioNorm, contrastBoost, eps;
    float sharpStartY, sharpScaleY, sharpStrengthMin, sharpStrengthScale, sharpLimitMin, sharpLimitScale;
};

inline NisConfig nis_config(float sharpness) {   // NVScalerUpdateConfig, NISHDRMode::None
    sharpness = saturate(sharpness);
    const float slider = sharpness - 0.5f;
    const float maxScale = slider >= 0.0f ? 1.25f : 1.75f;
    const float minScale = slider >= 0.0f ? 1.25f : 1.0f;
    const float limitScale = slider >= 0.0f ? 1.25f : 1.0f;
    const float kMaxContrastRatio = 10.0f, kSharpEndY = 0.9f;
    NisConfig c;
    c.detectRatio = 2.0f * 1127.0f / 1024.0f;
    c.detectThres = 64.0f / 1024.0f;
    c.minContrastRatio = 2.0f;
    c.sharpStartY = 0.45f;
    const float strengthMin = std::max(0.0f, 0.4f + slider * minScale * 1.2f);
    const float strengthMax = 1.6f + slider * maxScale * 1.8f;
    const float limitMin = std::max(0.1f, 0.14f + slider * limitScale * 0.32f);
    const float limitMax = 0.5f + slider * limitScale * 0.6f;
    c.ratioNorm = 1.0f / (kMaxContrastRatio - c.minContrastRatio);
    c.sharpScaleY = 1.0f / (kSharpEndY - c.sharpStartY);
    c.sharpStrengthMin = strengthMin;
    c.sharpStrengthScale = strengthMax - strengthMin;
    c.sharpLimitMin = limitMin;
    c.sharpLimitScale = limitMax - limitMin;
    c.contrastBoost = 1.0f;
    c.eps = 1.0f / 255.0f;
    return c;
}

inline float nis_luma(Rgb c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

// Edge weights (0, 90, 45, 135 degrees) of the 3x3 luma window p[i..i+2][j..j+2] (row, column).
inline void nis_edge(const float p[6][6], int i, int j, const NisConfig& c, float out[4]) {
    auto P = [&](int r, int q) { return p[r + i][q + j]; };
    const float g_0 = std::fabs(P(0, 0) + P(0, 1) + P(0, 2) - P(2, 0) - P(2, 1) - P(2, 2));
    const float g_45 = std::fabs(P(1, 0) + P(0, 0) + P(0, 1) - P(2, 1) - P(2, 2) - P(1, 2));
    const float g_90 = std::fabs(P(0, 0) + P(1, 0) + P(2, 0) - P(0, 2) - P(1, 2) - P(2, 2));
    const float g_135 = std::fabs(P(1, 0) + P(2, 0) + P(2, 1) - P(0, 1) - P(0, 2) - P(1, 2));
    const float g_0_90_max = std::max(g_0, g_90), g_0_90_min = std::min(g_0, g_90);
    const float g_45_135_max = std::max(g_45, g_135), g_45_135_min = std::min(g_45, g_135);
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (g_0_90_max + g_45_135_max == 0.0f) return;
    const float e_0_90 = std::min(g_0_90_max / (g_0_90_max + g_45_135_max), 1.0f);
    const float e_45_135 = 1.0f - e_0_90;
    const bool c_0_90 = (g_0_90_max > g_0_90_min * c.detectRatio) && (g_0_90_max > c.detectThres) && (g_0_90_max > g_45_135_min);
    const bool c_45_135 = (g_45_135_max > g_45_135_min * c.detectRatio) && (g_45_135_max > c.detectThres) && (g_45_135_max > g_0_90_min);
    const bool c_g_0_90 = g_0_90_max == g_0;
    const bool c_g_45_135 = g_45_135_max == g_45;
    const float f_e_0_90 = (c_0_90 && c_45_135) ? e_0_90 : 1.0f;
    const float f_e_45_135 = (c_0_90 && c_45_135) ? e_45_135 : 1.0f;
    out[0] = (c_0_90 && c_g_0_90) ? f_e_0_90 : 0.0f;
    out[1] = (c_0_90 && !c_g_0_90) ? f_e_0_90 : 0.0f;
    out[2] = (c_45_135 && c_g_45_135) ? f_e_45_135 : 0.0f;
    out[3] = (c_45_135 && !c_g_45_135) ? f_e_45_135 : 0.0f;
}

inline float nis_calc_lti(const float p[6], int phase, const NisConfig& c) {
    const bool selector = phase <= kNisPhaseCount / 2;
    float sel = selector ? p[0] : p[3];
    const float a_min = std::min(std::min(p[1], p[2]), sel), a_max = std::max(std::max(p[1], p[2]), sel);
    sel = selector ? p[2] : p[5];
    const float b_min = std::min(std::min(p[3], p[4]), sel), b_max = std::max(std::max(p[3], p[4]), sel);
    const float a_cont = a_max - a_min, b_cont = b_max - b_min;
    const float cont_ratio = std::max(a_cont, b_cont) / (std::min(a_cont, b_cont) + c.eps);
    return (1.0f - saturate((cont_ratio - c.minContrastRatio) * c.ratioNorm)) * c.contrastBoost;
}

inline float nis_eval_poly6(const float pxl[6], int phase, const NisConfig& c) {
    float y = 0.0f, y_usm = 0.0f;
    for (int i = 0; i < 6; ++i) y += kNisCoefScale[phase][i] * pxl[i];
    for (int i = 0; i < 6; ++i) y_usm += kNisCoefUsm[phase][i] * pxl[i];
    const float y_scale = 1.0f - saturate((y - c.sharpStartY) * c.sharpScaleY);
    const float y_sharpness = y_scale * c.sharpStrengthScale + c.sharpStrengthMin;
    y_usm *= y_sharpness;
    const float limit = (y_scale * c.sharpLimitScale + c.sharpLimitMin) * y;
    y_usm = std::min(limit, std::max(-limit, y_usm));
    y_usm *= nis_calc_lti(pxl, phase, c);
    return y + y_usm;
}

inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

inline float nis_dir_filters(const float p[6][6], float fx, float fy, const float w[4], const NisConfig& c) {
    float f = 0.0f;
    const int fx_int = int(fx * kNisPhaseCount), fy_int = int(fy * kNisPhaseCount);
    if (w[0] > 0.0f) {   // 0 degrees
        float t[6];
        for (int i = 0; i < 6; ++i) t[i] = lerpf(p[i][2], p[i][3], fx);
        f += nis_eval_poly6(t, fy_int, c) * w[0];
    }
    if (w[1] > 0.0f) {   // 90 degrees
        float t[6];
        for (int i = 0; i < 6; ++i) t[i] = lerpf(p[2][i], p[3][i], fy);
        f += nis_eval_poly6(t, fx_int, c) * w[1];
    }
    if (w[2] > 0.0f) {   // 45 degrees
        float b45 = 0.5f + 0.5f * (fx - fy);
        float t7[7];
        t7[1] = lerpf(p[2][1], p[1][2], b45);
        t7[3] = lerpf(p[3][2], p[2][3], b45);
        t7[5] = lerpf(p[4][3], p[3][4], b45);
        b45 -= 0.5f;
        const bool pos = b45 >= 0.0f;
        const float a = pos ? p[0][2] : p[2][0], b = pos ? p[1][3] : p[3][1], cc = pos ? p[2][4] : p[4][2], d = pos ? p[3][5] : p[5][3];
        t7[0] = lerpf(p[1][1], a, std::fabs(b45));
        t7[2] = lerpf(p[2][2], b, std::fabs(b45));
        t7[4] = lerpf(p[3][3], cc, std::fabs(b45));
        t7[6] = lerpf(p[4][4], d, std::fabs(b45));
        float t[6];
        float p45 = fx + fy;
        const int off = p45 >= 1.0f ? 1 : 0;
        if (off) p45 -= 1.0f;
        for (int i = 0; i < 6; ++i) t[i] = t7[i + off];
        f += nis_eval_poly6(t, int(p45 * kNisPhaseCount), c) * w[2];
    }
    if (w[3] > 0.0f) {   // 135 degrees
        float b135 = 0.5f * (fx + fy);
        float t7[7];
        t7[1] = lerpf(p[3][1], p[4][2], b135);
        t7[3] = lerpf(p[2][2], p[3][3], b135);
        t7[5] = lerpf(p[1][3], p[2][4], b135);
        b135 -= 0.5f;
        const bool pos = b135 >= 0.0f;
        const float a = pos ? p[5][2] : p[3][0], b = pos ? p[4][3] : p[2][1], cc = pos ? p[3][4] : p[1][2], d = pos ? p[2][5] : p[0][3];
        t7[0] = lerpf(p[4][1], a, std::fabs(b135));
        t7[2] = lerpf(p[3][2], b, std::fabs(b135));
        t7[4] = lerpf(p[2][3], cc, std::fabs(b135));
        t7[6] = lerpf(p[1][4], d, std::fabs(b135));
        float t[6];
        float p135 = 1.0f + (fx - fy);
        const int off = p135 >= 1.0f ? 1 : 0;
        if (off) p135 -= 1.0f;
        for (int i = 0; i < 6; ++i) t[i] = t7[i + off];
        f += nis_eval_poly6(t, int(p135 * kNisPhaseCount), c) * w[3];
    }
    return f;
}

inline Rgb nis_pixel(const Image& s, float sx, float sy, const NisConfig& c) {
    const float flx = std::floor(sx), fly = std::floor(sy);
    const float fx = sx - flx, fy = sy - fly;
    const int x0 = int(flx) - 2, y0 = int(fly) - 2;
    float p[6][6];   // [row][column], p[2][2] is the texel at (floor(sx), floor(sy))
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) p[i][j] = nis_luma(s.get(x0 + j, y0 + i));

    float e[2][2][4];   // edge maps of the texels (floor + i, floor + j), i = row
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) nis_edge(p, 1 + i, 1 + j, c, e[i][j]);
    float w[4];
    for (int k = 0; k < 4; ++k) {
        const float h0 = lerpf(e[0][0][k], e[0][1][k], fx);
        const float h1 = lerpf(e[1][0][k], e[1][1][k], fx);
        w[k] = lerpf(h0, h1, fy);
    }
    const int fx_int = int(fx * kNisPhaseCount), fy_int = int(fy * kNisPhaseCount);
    float h_acc = 0.0f;   // FilterNormal
    for (int j = 0; j < 6; ++j) {
        float v_acc = 0.0f;
        for (int i = 0; i < 6; ++i) v_acc += p[i][j] * kNisCoefScale[fy_int][i];
        h_acc += v_acc * kNisCoefScale[fx_int][j];
    }
    const float baseWeight = 1.0f - w[0] - w[1] - w[2] - w[3];
    float opY = h_acc * baseWeight;
    opY += nis_dir_filters(p, fx, fy, w, c);

    const Rgb op = bilinear_at(s, sx, sy);
    const float corr = opY - nis_luma(op);
    return rgb_clamp(op + Rgb{corr, corr, corr}, 0.0f, 1.0f);
}

inline Image nis(const Image& s, int dw, int dh, float sharpness) {
    const NisConfig c = nis_config(sharpness);
    Image d(dw, dh);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) d.set(x, y, nis_pixel(s, src_pos(x, dw, s.w), src_pos(y, dh, s.h), c));
    return d;
}

}  // namespace ref
}  // namespace nueup

#endif
