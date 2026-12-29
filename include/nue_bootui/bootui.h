/*
 * NUE engine - the windows of the first run (library nue_bootui).
 *
 * Before a game's own first frame the runtime has things to say: where the user's game files go, how far the one-time
 * preparation of those files is, what went wrong. This module draws that, the same on every system, with the look of the
 * figures of the README: the warm black, the amber signal, the 5x7 dot matrix and the wordmark in scan lines.
 *
 * There is one window and three kinds of content. Every kind is the same box, so nothing moves when the kind changes:
 *
 *     +--[ game ]---------------------------[ ERR code ]--+     the strip: the game's name; an error shows its code at the right
 *     |  TITLE IN DOTS                                    |     the title
 *     |  place A                                          |     LOADING: the bar and the percentage; MESSAGE, ERROR: a line with a square in front
 *     |  place B                                          |     LOADING: what it is doing; ERROR: what to do
 *     +---------------------------------------------------+
 *
 * The module only shows what it is given: it reads no files, starts no work and takes no input. It has no buttons.
 * Text is ASCII and is drawn in capitals; a letter the dot matrix does not have is drawn as a small box.
 *
 * Two layers:
 *   nue_bootui_build   the layout of one frame as coloured rectangles. No graphics module is needed; the tests use it.
 *   nue_bootui_draw    those rectangles through bgfx, into one view. Needs a build with NUE_WITH_GFX; without it the
 *                      function answers NUE_ERR_UNSUPPORTED.
 *
 * Thread: a nue_bootui is used by one thread at a time; nue_bootui_draw is [render] (the thread that owns bgfx).
 * The header is not under include/nue and is not part of the ABI guard of the core yet.
 */
#ifndef NUE_BOOTUI_H
#define NUE_BOOTUI_H

#include "nue/base.h"
#include "nue/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The module is a separate static (or shared) library: it has its own export macro, independent of the libnue one. */
#if defined(NUE_BOOTUI_BUILD_SHARED) && defined(_WIN32)
#  define NUE_BOOTUI_API __declspec(dllexport)
#elif defined(NUE_BOOTUI_USE_SHARED) && defined(_WIN32)
#  define NUE_BOOTUI_API __declspec(dllimport)
#elif defined(NUE_BOOTUI_BUILD_SHARED) || defined(NUE_BOOTUI_USE_SHARED)
#  define NUE_BOOTUI_API __attribute__((visibility("default")))
#else
#  define NUE_BOOTUI_API
#endif

#define NUE_BOOTUI_API_VERSION 1u

NUE_DEFINE_HANDLE(nue_bootui);

typedef enum nue_bootui_kind {
    NUE_BOOTUI_MESSAGE = 0,     /* a title and one line */
    NUE_BOOTUI_LOADING = 1,     /* a title, the bar with its percentage, and what it is doing */
    NUE_BOOTUI_ERROR   = 2      /* a code, a title, what happened and what to do */
} nue_bootui_kind;

/* What the window shows in a frame. Strings are read during the call only; NULL is an empty string. */
typedef struct nue_bootui_window {
    uint32_t struct_size;
    uint32_t kind;                  /* nue_bootui_kind */
    const char* game;               /* the strip */
    const char* title;              /* the title in dots; a change of title is shown settling letter by letter */
    const char* line_a;             /* MESSAGE, ERROR: the line with the square in front */
    const char* line_b;             /* LOADING: what it is doing (left). ERROR: what to do */
    const char* line_b_end;         /* LOADING: the right end of place B, such as the file being worked on */
    const char* code;               /* ERROR: four letters and digits, such as "D15K" */
    float progress;                 /* LOADING: 0 to 1 */
    uint32_t reserved[4];
} nue_bootui_window;

typedef struct nue_bootui_desc {
    uint32_t struct_size;
    const char* device;             /* the right end of the top bar, such as "WINDOWS ARM64 - ADRENO X1-85 - VULKAN 1.3"; copied; NULL = nothing */
    uint32_t scale;                 /* device pixels per unit of the layout; 0 = chosen from the size of the frame */
    uint16_t view;                  /* nue_bootui_draw: the bgfx view it draws into */
    uint16_t reserved0;
    uint32_t reserved[4];
} nue_bootui_desc;

/* One rectangle of a frame, in device pixels with the origin at the top left. Rectangles are opaque and are drawn in order. */
typedef struct nue_bootui_quad {
    float x, y, w, h;
    uint32_t rgba;                  /* 0xRRGGBBAA */
} nue_bootui_quad;

/* Where things ended up in the last frame built, for a caller that places something of its own and for the tests. Device pixels. */
typedef struct nue_bootui_metrics {
    uint32_t struct_size;
    uint32_t scale;                 /* the one used */
    nue_bool narrow;                /* the layout for upright and small frames */
    float box_x, box_y, box_w, box_h;
    float title_x, title_y, title_w, title_h;
    uint32_t title_lines, line_a_lines, line_b_lines;
    uint32_t bar_cells, bar_lit;    /* LOADING: cells of the bar and how many are fully lit */
    uint32_t quads;                 /* rectangles of the frame */
    uint32_t reserved[4];
} nue_bootui_metrics;

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_create(const nue_bootui_desc* desc, nue_bootui* out_ui);
NUE_BOOTUI_API void NUE_CALL nue_bootui_destroy(nue_bootui ui);

/* The frame as rectangles. `time_seconds` is any clock that goes forward; everything that moves is a function of it and of the
 * moment the title last changed, so the same calls give the same frame. NUE_ERR_BUFFER_TOO_SMALL when `capacity` is less than
 * *out_count (which is then the number needed; out may be NULL with capacity 0 to ask). */
NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_build(nue_bootui ui, const nue_bootui_window* window, int32_t pixel_width, int32_t pixel_height,
                                                    double time_seconds, nue_bootui_quad* out, uint32_t capacity, uint32_t* out_count);
NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_get_metrics(nue_bootui ui, nue_bootui_metrics* out);

/* [render] Builds the frame for the back buffer of `gfx` at the engine's clock and submits it to the view: it sets the view's rectangle,
 * clear colour and transform. The caller presents (nue_gfx_present). After a device reset the module makes its GPU objects again by itself.
 * NUE_ERR_UNSUPPORTED in a build without the graphics module. */
NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_draw(nue_bootui ui, nue_gfx gfx, const nue_bootui_window* window);

/* The general errors of a first run. Their codes are four letters and digits that read as the word. */
typedef enum nue_bootui_error {
    NUE_BOOTUI_ERROR_MISSING_FILES = 0,   /* M1S5  MISSING SECTORS  files of the game are not in the folder */
    NUE_BOOTUI_ERROR_CORRUPT_FILE  = 1,   /* C0RR  CORRUPT BLOCK    a file is not the one expected */
    NUE_BOOTUI_ERROR_DISK_FULL     = 2,   /* D15K  DISK SATURATED   not enough free space */
    NUE_BOOTUI_ERROR_ACCESS_DENIED = 3,   /* D3NY  ACCESS DENIED    the place of the installed game could not be written */
    NUE_BOOTUI_ERROR_GPU_REJECTED  = 4,   /* GPU0  GPU REJECTED     the graphics chip lacks what the game needs */
    NUE_BOOTUI_ERROR_HALTED        = 5,   /* H4LT  PROCESS HALTED   the preparation stopped half way; it goes on where it stopped */
    NUE_BOOTUI_ERROR_UNKNOWN       = 6,   /* F4LT  UNKNOWN FAULT    anything else */
    NUE_BOOTUI_ERROR_COUNT         = 7
} nue_bootui_error;

/* Fills `out` with the window of a general error: kind, code, title and what to do. `what_happened` becomes line_a; NULL gives the
 * error's own short text. The strings it sets are constants of the library. The caller sets `game`. */
NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_error_window(nue_bootui_error error, const char* what_happened, nue_bootui_window* out);

#ifdef __cplusplus
}
#endif
#endif /* NUE_BOOTUI_H */
