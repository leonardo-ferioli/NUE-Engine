// The first-run windows: the object behind the C API. It remembers when the title last changed (the title settles and tears for
// a moment after it does), keeps the last frame's rectangles, and owns what the drawing keeps on the graphics card.
#include "nue_bootui/bootui.h"

#include "draw.hpp"
#include "layout.hpp"
#include "tables.hpp"

#include "nue/core.h"

#include <cstddef>
#include <cstring>
#include <new>
#include <string>
#include <vector>

struct nue_bootui_s {
    std::string device;
    uint32_t scale = 0;
    uint16_t view = 0;

    bool seen = false;                  // a window has been shown
    uint32_t kind = 0;
    std::string title;
    double changed_at = 0.0;            // on the caller's clock

    std::vector<nue::bootui::Quad> quads;
    nue_bootui_metrics metrics{};
    nue::bootui::Gpu* gpu = nullptr;
};

namespace {

using namespace nue::bootui;

const char* text_or_empty(const char* s) { return s ? s : ""; }

// The frame of `window` at `time` into ui->quads.
nue_result build(nue_bootui ui, const nue_bootui_window* window, int width, int height, double time) {
    if (!ui) return NUE_ERR_INVALID_HANDLE;
    if (!window || window->struct_size < offsetof(nue_bootui_window, reserved) || window->kind > NUE_BOOTUI_ERROR) return NUE_ERR_INVALID_ARGUMENT;
    if (width <= 0 || height <= 0) return NUE_ERR_INVALID_ARGUMENT;

    Content c;
    c.kind = window->kind;
    c.game = text_or_empty(window->game);
    c.title = text_or_empty(window->title);
    c.line_a = text_or_empty(window->line_a);
    c.line_b = text_or_empty(window->line_b);
    c.line_b_end = text_or_empty(window->line_b_end);
    c.code = text_or_empty(window->code);
    c.progress = window->progress;

    if (!ui->seen || ui->kind != c.kind || ui->title != c.title) {
        ui->seen = true;
        ui->kind = c.kind;
        ui->title = c.title;
        ui->changed_at = time;
    }
    Frame f;
    f.width = width;
    f.height = height;
    f.time = time;
    f.title_age = time >= ui->changed_at ? time - ui->changed_at : 0.0;
    f.scale = ui->scale;
    f.device = ui->device;

    ui->quads.clear();
    ui->metrics = nue_bootui_metrics{};
    ui->metrics.struct_size = sizeof(nue_bootui_metrics);
    layout(c, f, ui->quads, ui->metrics);
    return NUE_OK;
}

}  // namespace

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_create(const nue_bootui_desc* desc, nue_bootui* out_ui) {
    if (!out_ui) return NUE_ERR_INVALID_ARGUMENT;
    *out_ui = nullptr;
    if (desc && desc->struct_size < offsetof(nue_bootui_desc, reserved0)) return NUE_ERR_INVALID_ARGUMENT;
    nue_bootui ui = new (std::nothrow) nue_bootui_s();
    if (!ui) return NUE_ERR_OUT_OF_MEMORY;
    if (desc) {
        ui->device = text_or_empty(desc->device);
        ui->scale = desc->scale > 64 ? 64 : desc->scale;
        ui->view = desc->view;
    }
    *out_ui = ui;
    return NUE_OK;
}

NUE_BOOTUI_API void NUE_CALL nue_bootui_destroy(nue_bootui ui) {
    if (!ui) return;
    nue::bootui::draw_release(ui->gpu, true);
    delete ui;
}

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_build(nue_bootui ui, const nue_bootui_window* window, int32_t pixel_width, int32_t pixel_height,
                                                    double time_seconds, nue_bootui_quad* out, uint32_t capacity, uint32_t* out_count) {
    const nue_result r = build(ui, window, pixel_width, pixel_height, time_seconds);
    if (NUE_FAILED(r)) return r;
    const uint32_t count = uint32_t(ui->quads.size());
    if (out_count) *out_count = count;
    if (capacity < count || (count && !out)) return NUE_ERR_BUFFER_TOO_SMALL;
    static_assert(sizeof(nue_bootui_quad) == sizeof(nue::bootui::Quad), "the public rectangle and the internal one are the same thing");
    if (count) std::memcpy(out, ui->quads.data(), size_t(count) * sizeof(nue_bootui_quad));
    return NUE_OK;
}

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_get_metrics(nue_bootui ui, nue_bootui_metrics* out) {
    if (!ui) return NUE_ERR_INVALID_HANDLE;
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    if (!ui->metrics.struct_size) return NUE_ERR_BAD_STATE;            // no frame was built yet
    *out = ui->metrics;
    return NUE_OK;
}

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_draw(nue_bootui ui, nue_gfx gfx, const nue_bootui_window* window) {
    if (!ui) return NUE_ERR_INVALID_HANDLE;
    if (!nue::bootui::draw_available()) return NUE_ERR_UNSUPPORTED;
    if (!gfx) return NUE_ERR_INVALID_ARGUMENT;
    nue_gfx_native native{};
    native.struct_size = sizeof native;
    nue_result r = nue_gfx_get_native(gfx, &native);
    if (NUE_FAILED(r)) return r;
    if (!native.bgfx_initialized) return NUE_ERR_BAD_STATE;
    if (native.pixel_width <= 0 || native.pixel_height <= 0) return NUE_OK_NOOP;       // nothing to draw into (minimised, surface lost)
    r = build(ui, window, native.pixel_width, native.pixel_height, double(nue_time_ns()) * 1.0e-9);
    if (NUE_FAILED(r)) return r;
    return nue::bootui::draw_frame(ui->gpu, ui->view, native.pixel_width, native.pixel_height, native.generation, nue::bootui::palette().bg, ui->quads);
}
