#include "layout.hpp"

#include "tables.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace nue::bootui {

namespace {

using Letters = std::vector<uint8_t>;
using Range = std::pair<size_t, size_t>;            // [first, second) into a Letters

const double kTwoPi = 6.283185307179586;

// Sizes in units of the layout. With one line of everything a window is 180 units high, whatever its kind.
const float kStrip = 38.0f;                         // the strip with the game's name
const float kTitleTop = 58.0f, kTitlePitch = 4.0f;  // the title: 7 rows of dots, 4 units from dot to dot
const float kTitleLine = 28.0f, kTitleGap = 8.0f;
const float kPlaceA = 18.0f;                        // height of the bar, and of the first line of text
const float kLineStep = 12.0f;                      // from one line of small text to the next
const float kCell = 9.0f, kCellStep = 12.0f;        // a cell of the bar
const float kPercentRoom = 104.0f;                  // kept at the right of the bar for "100%"

// Words onto lines of at most `max` letters. A word longer than a line is cut where the line ends.
std::vector<Range> wrap(const Letters& s, size_t max) {
    std::vector<Range> lines;
    if (max == 0) max = 1;
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        while (i < n && s[i] == kLetterSpace) ++i;
        if (i >= n) break;
        size_t next = n;
        if (n - i > max) {
            next = i + max;                                             // cut here unless a word crosses it
            if (s[next] != kLetterSpace) {
                size_t j = next;
                while (j > i && s[j - 1] != kLetterSpace) --j;          // start of the word that crosses the end of the line
                if (j > i) next = j;
            }
        }
        size_t end = next;
        while (end > i && s[end - 1] == kLetterSpace) --end;
        lines.push_back(Range(i, end));
        i = next;
    }
    return lines;
}

float clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }      // a NaN is 0

// How many letters of the small face fit in `room` units.
size_t fit(float room, float advance, bool bold) {
    const float last = bold ? 6.0f : 5.0f;
    return room < last ? 0 : size_t((room - last) / advance) + 1;
}

}  // namespace

uint32_t auto_scale(int width, int height, bool* narrow) {
    int k;
    bool small;
    if (width >= height) {
        k = std::max(1, int(std::floor(double(width) * 0.62 / 560.0)));      // the window takes up to 62 % of the width
        while (k > 1 && height / k < 400) --k;
        small = width / k < 640;
    } else {
        k = std::max(1, int(std::floor(double(width) * 0.92 / 328.0)));      // upright: it takes almost all of it
        while (k > 1 && height / k < 420) --k;
        small = true;
    }
    if (narrow) *narrow = small;
    return uint32_t(k);
}

void layout(const Content& c, const Frame& f, std::vector<Quad>& out, nue_bootui_metrics& m) {
    const Palette& P = palette();
    const size_t first_quad = out.size();
    bool narrow = false;
    uint32_t k = auto_scale(f.width, f.height, &narrow);
    if (f.scale) { k = f.scale; narrow = f.width / int(k) < 640 || f.height > f.width; }
    const int vw = std::max(1, f.width / int(k)), vh = std::max(1, f.height / int(k));
    Canvas cv(out, int(k), (f.width - vw * int(k)) / 2, (f.height - vh * int(k)) / 2);
    const uint32_t tick = uint32_t(std::fmod(std::floor(f.time * 25.0), 16777216.0));   // the noise changes 25 times a second

    // ---- the ground: the warm black and its grid of dots
    cv.rect_px(0.0f, 0.0f, float(f.width), float(f.height), P.bg);
    for (int y = 0; y < vh; y += 20)
        for (int x = 0; x < vw; x += 20) cv.rect(float(x), float(y), 1.0f, 1.0f, P.grid);

    // ---- the top bar: the wordmark in scan lines with the amber band that runs down it, RECOMP, and the device
    const float mx = narrow ? 16.0f : 48.0f, top = narrow ? 20.0f : 30.0f, logo_w = narrow ? 72.0f : 96.0f;
    const Logo& L = logo();
    const float unit = logo_w / float(L.cols), logo_h = float(L.rows) * unit;
    const float row_px = float(L.every) * unit * float(k);                           // device pixels between two listed rows
    const int skip = std::max(1, int(std::ceil(2.0f / row_px)));                     // at small scales one row out of `skip`, so the lines stay apart
    const float line_h = std::max(1.0f / float(k), float(L.every) * unit * float(skip) * 0.62f);
    const float band_h = narrow ? 9.0f : 12.0f;
    const float band_y = top - band_h + float(std::fmod(f.time, 4.0) / 4.0) * (logo_h + 2.0f * band_h);
    for (uint32_t i = 0; i < L.count; ++i) {
        const uint16_t* run = L.runs[i];
        if ((run[0] / L.every) % uint16_t(skip)) continue;
        const float y = top + float(run[0]) * unit;
        const bool lit = y + line_h > band_y && y < band_y + band_h;
        cv.rect(mx + float(run[1]) * unit, y, float(run[2] - run[1]) * unit, line_h, lit ? P.amber : P.ink);
    }
    const Letters recomp = letters("RECOMP"), device = letters(f.device);
    const float label_adv = narrow ? 11.0f : 14.0f, label_x = mx + logo_w + 16.0f, label_y = std::round(top + logo_h / 2.0f - 3.5f);
    cv.text(recomp.data(), recomp.size(), label_x, label_y, P.amber, label_adv, true);
    float bar_bottom = top + logo_h;
    if (!device.empty()) {
        const float dw = Canvas::text_width(device.size(), 8.0f, false);
        if (label_x + Canvas::text_width(recomp.size(), label_adv, true) + 24.0f + dw <= float(vw) - mx) {
            cv.text(device.data(), device.size(), float(vw) - mx - dw, label_y, P.mute, 8.0f);
        } else {                                                                     // no room beside the wordmark: a line of its own under it
            const float y = top + logo_h + 10.0f;
            cv.text(device.data(), std::min(device.size(), fit(float(vw) - 2.0f * mx, 8.0f, false)), mx, y, P.mute, 8.0f);
            bar_bottom = y + 7.0f;
        }
    }
    const float rule_y = bar_bottom + (narrow ? 12.0f : 18.0f);
    cv.rect(mx, rule_y, float(vw) - 2.0f * mx, 1.0f, P.line);

    // ---- the window: sizes first, because its height follows from how the texts wrap
    const float box_w = narrow ? float(std::min(328, std::max(120, vw - 24))) : 560.0f;
    const float pad = narrow ? 16.0f : 30.0f, inner = box_w - 2.0f * pad;
    const bool loading = c.kind == NUE_BOOTUI_LOADING, error = c.kind == NUE_BOOTUI_ERROR;
    const uint32_t signal = error ? P.hot : P.amber;

    const Letters title = letters(c.title);
    std::vector<Range> title_lines = wrap(title, std::max<size_t>(1, size_t((inner + kTitlePitch) / (6.0f * kTitlePitch))));
    if (title_lines.empty()) title_lines.push_back(Range(0, 0));
    const Letters line_a = letters(c.line_a), line_b = letters(c.line_b), line_b_end = letters(c.line_b_end);
    const size_t per_line = std::max<size_t>(1, fit(inner - 20.0f, 7.0f, false));
    std::vector<Range> a_lines, b_lines;
    if (!loading) { a_lines = wrap(line_a, per_line); b_lines = wrap(line_b, per_line); }

    const float n_title = float(title_lines.size());
    const float place_a = kTitleTop + n_title * kTitleLine + (n_title - 1.0f) * kTitleGap + 24.0f;
    const float a_h = kPlaceA + (a_lines.size() > 1 ? float(a_lines.size() - 1) * kLineStep : 0.0f);
    const float place_b = place_a + a_h + 17.0f;
    const float b_h = 7.0f + (b_lines.size() > 1 ? float(b_lines.size() - 1) * kLineStep : 0.0f);
    const float box_h = place_b + b_h + 28.0f;
    const float bx = std::round((float(vw) - box_w) / 2.0f);
    float by = std::round((float(vh) - box_h) / 2.0f + 8.0f);
    if (by + box_h > float(vh) - 8.0f) by = float(vh) - 8.0f - box_h;
    if (by < rule_y + 12.0f) by = rule_y + 12.0f;
    const float x0 = bx + pad, x1 = bx + box_w - pad;

    cv.rect(bx, by, box_w, box_h, P.box);
    cv.rect(bx, by, box_w, kStrip, P.panel);
    cv.rect(bx, by, box_w, 1.0f, P.line);
    cv.rect(bx, by + box_h - 1.0f, box_w, 1.0f, P.line);
    cv.rect(bx, by, 1.0f, box_h, P.line);
    cv.rect(bx + box_w - 1.0f, by, 1.0f, box_h, P.line);
    cv.rect(bx, by + kStrip, box_w, 1.0f, P.line);
    const float arm = 14.0f, thick = 1.6f, l = bx - 1.0f, r = bx + box_w + 1.0f, t = by - 1.0f, b = by + box_h + 1.0f;     // the corner marks of the figures
    cv.rect(l, t, arm, thick, P.amber);         cv.rect(l, t, thick, arm, P.amber);
    cv.rect(r - arm, t, arm, thick, P.amber);   cv.rect(r - thick, t, thick, arm, P.amber);
    cv.rect(l, b - thick, arm, thick, P.amber); cv.rect(l, b - arm, thick, arm, P.amber);
    cv.rect(r - arm, b - thick, arm, thick, P.amber); cv.rect(r - thick, b - arm, thick, arm, P.amber);

    // ---- the strip: the game's name, and the code of an error at its right
    float game_room = inner;
    if (error && !c.code.empty()) {
        Letters tag = letters("ERR ");
        const Letters code = letters(c.code);
        tag.insert(tag.end(), code.begin(), code.begin() + std::min<size_t>(code.size(), 8));
        const float w = Canvas::text_width(tag.size(), 9.0f, true);
        cv.text(tag.data(), tag.size(), x1 - w, by + 16.0f, P.hot, 9.0f, true);
        game_room = inner - w - 16.0f;
    }
    const Letters game = letters(c.game);
    cv.text(game.data(), std::min(game.size(), fit(game_room, 9.0f, true)), x0, by + 16.0f, P.ink, 9.0f, true);

    // ---- the title: a ghost that breathes behind the dots; while it is new, the letters settle from noise and rows tear
    Letters shown = title;
    if (f.title_age < 0.34) {
        const size_t done = size_t(double(title.size()) * std::max(0.0, f.title_age) / 0.34);
        for (size_t i = done; i < shown.size(); ++i) {
            if (shown[i] == kLetterSpace) continue;
            const uint32_t pick = hash32(tick * 31u + uint32_t(i) * 7u) % 36u;                // a capital or a digit
            shown[i] = uint8_t(pick < 26 ? ('A' - 0x20) + pick : ('0' - 0x20) + (pick - 26));
        }
    }
    const float ghost_px = std::round(float((2.0 + 0.6 * std::sin(f.time * kTwoPi / 1.9)) * double(k)));
    const uint32_t ghost = mix(P.box, signal, 0.62f);
    int tear[7] = {0, 0, 0, 0, 0, 0, 0};
    const float torn = f.title_age < 0.3 ? float(1.0 - std::max(0.0, f.title_age) / 0.3) : 0.0f;
    if (torn > 0.0f) {
        const int rows = 1 + int(torn * 2.5f);
        for (int j = 0; j < rows; ++j)
            tear[hash32(tick * 13u + uint32_t(j) * 5u) % 7u] = int(std::lround((noise(tick * 17u + uint32_t(j) * 3u) - 0.5f) * 26.0f * torn * float(k)));
    }
    float title_w = 0.0f;
    for (size_t i = 0; i < title_lines.size(); ++i) {
        const Range& line = title_lines[i];
        cv.dots(shown.data() + line.first, line.second - line.first, x0, by + kTitleTop + float(i) * (kTitleLine + kTitleGap), kTitlePitch, P.ink, ghost,
                ghost_px, torn > 0.0f ? tear : nullptr);
        title_w = std::max(title_w, Canvas::dots_width(line.second - line.first, kTitlePitch));
    }

    // ---- place A and place B
    const float ya = by + place_a, yb = by + place_b;
    uint32_t cells = 0, lit = 0;
    if (loading) {
        cells = uint32_t(std::max(1, int((inner - kPercentRoom + (kCellStep - kCell)) / kCellStep)));
        const float progress = clamp01(c.progress), filled = progress * float(cells);
        const float wave = float(std::fmod(f.time * 22.0, double(cells + 8))) - 4.0f;
        for (uint32_t i = 0; i < cells; ++i) {
            const float cx = x0 + float(i) * kCellStep;
            if (float(i + 1) <= filled) {                                            // lit, with the crest of the wave where it passes
                cv.rect(cx, ya, kCell, kPlaceA, mix(P.amber, P.light, std::max(0.0f, 1.0f - std::fabs(float(i) - wave) / 3.0f)));
                ++lit;
            } else if (float(i) < filled) {                                          // the cell at the front lights up as the work goes on
                const float part = filled - float(i);
                cv.rect(cx - 3.0f, ya - 3.0f, kCell + 6.0f, kPlaceA + 6.0f, mix(P.box, P.hot, 0.28f * part));
                cv.rect(cx, ya, kCell, kPlaceA, mix(P.panel, P.hot, 0.25f + 0.75f * part));
            } else {
                cv.rect(cx, ya, kCell, kPlaceA, P.line);
                cv.rect(cx + 1.0f, ya + 1.0f, kCell - 2.0f, kPlaceA - 2.0f, P.panel);
            }
        }
        char number[8];
        std::snprintf(number, sizeof number, "%d%%", int(progress * 100.0f));
        const Letters percent = letters(number);
        cv.dots(percent.data(), percent.size(), x1 - Canvas::dots_width(percent.size(), kTitlePitch), ya - 5.0f, kTitlePitch, P.amber, mix(P.box, P.hot, 0.6f),
                ghost_px, nullptr);
        const size_t left = std::min(line_b.size(), fit(inner, 7.0f, false));
        cv.text(line_b.data(), left, x0, yb, P.soft);
        const size_t right = std::min(line_b_end.size(), fit(inner - Canvas::text_width(left, 7.0f, false) - 24.0f, 7.0f, false));
        if (right >= 4 || right == line_b_end.size())                                // the end of a path says more than its start
            cv.text(line_b_end.data() + (line_b_end.size() - right), right, x1 - Canvas::text_width(right, 7.0f, false), yb, P.mute);
    } else {
        // An error writes its two lines out; a message shows them at once.
        size_t show_a = line_a.size(), show_b = line_b.size();
        if (error) {
            show_a = std::min(show_a, size_t(std::max(0.0, (f.title_age - 0.35) * 60.0)));
            show_b = std::min(show_b, size_t(std::max(0.0, (f.title_age - 0.95) * 60.0)));
        }
        if (!a_lines.empty()) {
            const float pulse = float(0.55 + 0.45 * std::sin(f.time * kTwoPi / 1.1));
            cv.rect(x0, ya + 5.0f, 8.0f, 8.0f, mix(P.box, signal, 0.3f + 0.7f * pulse));
        }
        for (size_t i = 0; i < a_lines.size(); ++i) {
            const Range& line = a_lines[i];
            if (show_a <= line.first) break;
            cv.text(line_a.data() + line.first, std::min(line.second, show_a) - line.first, x0 + 20.0f, ya + 5.0f + float(i) * kLineStep, P.ink);
        }
        float end_x = x0 + 20.0f, end_y = yb;
        for (size_t i = 0; i < b_lines.size(); ++i) {
            const Range& line = b_lines[i];
            if (show_b <= line.first) break;
            const size_t count = std::min(line.second, show_b) - line.first;
            cv.text(line_b.data() + line.first, count, x0 + 20.0f, yb + float(i) * kLineStep, P.soft);
            end_x = x0 + 20.0f + Canvas::text_width(count, 7.0f, false) + 5.0f;
            end_y = yb + float(i) * kLineStep;
        }
        if (error && !line_b.empty() && show_b >= line_b.size() && std::fmod(f.time, 0.8) < 0.4) cv.rect(end_x, end_y - 2.0f, 6.0f, 10.0f, P.amber);
    }

    const float kf = float(k), ox = float((f.width - vw * int(k)) / 2), oy = float((f.height - vh * int(k)) / 2);
    m.scale = k;
    m.narrow = narrow ? NUE_TRUE : NUE_FALSE;
    m.box_x = bx * kf + ox; m.box_y = by * kf + oy; m.box_w = box_w * kf; m.box_h = box_h * kf;
    m.title_x = x0 * kf + ox; m.title_y = (by + kTitleTop) * kf + oy; m.title_w = title_w * kf;
    m.title_h = (n_title * kTitleLine + (n_title - 1.0f) * kTitleGap) * kf;
    m.title_lines = uint32_t(title_lines.size());
    m.line_a_lines = uint32_t(a_lines.size());
    m.line_b_lines = uint32_t(loading ? (line_b.empty() ? 0 : 1) : b_lines.size());
    m.bar_cells = cells;
    m.bar_lit = lit;
    m.quads = uint32_t(out.size() - first_quad);
}

}  // namespace nue::bootui
