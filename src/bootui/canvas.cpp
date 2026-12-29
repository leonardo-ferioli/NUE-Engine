#include "canvas.hpp"

#include "tables.hpp"

#include <cmath>

namespace nue::bootui {

uint32_t mix(uint32_t a, uint32_t b, float k) {
    if (k <= 0.0f) return a;
    if (k >= 1.0f) return b;
    uint32_t out = 0;
    for (int shift = 24; shift >= 8; shift -= 8) {
        const float x = float((a >> shift) & 0xffu), y = float((b >> shift) & 0xffu);
        out |= uint32_t(std::lround(x + (y - x) * k)) << shift;
    }
    return out | 0xffu;
}

uint32_t hash32(uint32_t n) {
    n ^= n >> 16; n *= 0x7feb352du;
    n ^= n >> 15; n *= 0x846ca68bu;
    n ^= n >> 16;
    return n;
}

std::vector<uint8_t> letters(std::string_view s) {
    std::vector<uint8_t> out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 'a' && c <= 'z') out.push_back(uint8_t(c - 'a' + 'A' - 0x20));
        else if (c >= 0x20 && c < 0x60) out.push_back(uint8_t(c - 0x20));
        else if (c == '\t' || c == '\n' || c == '\r') out.push_back(kLetterSpace);
        else if (c == 0xc2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0xb7) { out.push_back(kLetterMiddleDot); ++i; }
        else if (c >= 0x80 && c < 0xc0) continue;                       // the rest of a letter of several bytes
        else out.push_back(kLetterMissing);
    }
    return out;
}

void Canvas::rect_px(float x, float y, float w, float h, uint32_t rgba) {
    if (w <= 0.0f || h <= 0.0f) return;
    out_.push_back(Quad{x, y, w, h, rgba});
}

void Canvas::rect(float x, float y, float w, float h, uint32_t rgba) {
    if (w <= 0.0f || h <= 0.0f) return;
    const float k = float(k_);
    float x0 = std::round(x * k), y0 = std::round(y * k), x1 = std::round((x + w) * k), y1 = std::round((y + h) * k);
    if (x1 <= x0) x1 = x0 + 1.0f;
    if (y1 <= y0) y1 = y0 + 1.0f;
    out_.push_back(Quad{x0 + float(ox_), y0 + float(oy_), x1 - x0, y1 - y0, rgba});
}

void Canvas::dots(const uint8_t* text, size_t count, float x, float y, float pitch, uint32_t rgba, uint32_t ghost, float ghost_px, const int* tear) {
    const float k = float(k_);
    const float cell = std::round(pitch * k);                                // device pixels from one dot to the next
    const float dot = std::fmax(1.0f, std::round(pitch * 0.78f * k));        // and of a dot
    const float bx = std::round(x * k) + float(ox_), by = std::round(y * k) + float(oy_);
    // First the ghost, then the letters over it. A torn row is drawn once, pushed sideways, in the ghost colour.
    for (int pass = (ghost && ghost_px != 0.0f) ? 0 : 1; pass < 2; ++pass) {
        for (size_t i = 0; i < count; ++i) {
            const uint8_t* rows = glyph_rows(text[i]);
            for (int r = 0; r < 7; ++r) {
                const int shift = (tear && ghost) ? tear[r] : 0;
                if (pass == 0 && shift) continue;
                const float dx = pass == 0 ? ghost_px : float(shift);
                const uint32_t colour = (pass == 0 || shift) ? ghost : rgba;
                for (int c = 0; c < 5; ++c)
                    if (rows[r] & (0x10u >> c)) out_.push_back(Quad{bx + (float(i) * 6.0f + float(c)) * cell + dx, by + float(r) * cell, dot, dot, colour});
            }
        }
    }
}

void Canvas::text(const uint8_t* text, size_t count, float x, float y, uint32_t rgba, float advance, bool bold) {
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* rows = glyph_rows(text[i]);
        const float gx = x + float(i) * advance;
        for (int r = 0; r < 7; ++r) {
            int c = 0;
            while (c < 5) {                                                  // one rectangle for every run of lit cells
                if (!(rows[r] & (0x10u >> c))) { ++c; continue; }
                int e = c;
                while (e < 5 && (rows[r] & (0x10u >> e))) ++e;
                rect(gx + float(c), y + float(r), float(e - c) + (bold ? 1.0f : 0.0f), 1.0f, rgba);
                c = e;
            }
        }
    }
}

}  // namespace nue::bootui
