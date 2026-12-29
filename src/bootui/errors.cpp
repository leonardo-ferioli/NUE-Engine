// The general errors of a first run: their codes, their names and what to do about each.
#include "nue_bootui/bootui.h"

#include <cstddef>

namespace {

struct General { const char* code; const char* title; const char* what; const char* fix; };

// The codes are four letters and digits that read as the word, so that they can be said aloud and remembered.
const General kErrors[NUE_BOOTUI_ERROR_COUNT] = {
    {"M1S5", "MISSING SECTORS", "GAME FILES NOT FOUND",          "RELOAD FULL GAME FOLDER // RELAUNCH"},
    {"C0RR", "CORRUPT BLOCK",   "HASH MISMATCH",                 "RECOPY FILE FROM SOURCE // RELAUNCH"},
    {"D15K", "DISK SATURATED",  "NOT ENOUGH FREE SPACE",         "PURGE SPACE // RELAUNCH"},
    {"D3NY", "ACCESS DENIED",   "WRITE REFUSED // NUE LAUNCHER", "GRANT ACCESS // RELAUNCH"},
    {"GPU0", "GPU REJECTED",    "CHIP LACKS REQUIRED CAPS",      "UPDATE DRIVER // RELAUNCH"},
    {"H4LT", "PROCESS HALTED",  "STOPPED // STATE SAVED",        "RELAUNCH TO RESUME"},
    {"F4LT", "UNKNOWN FAULT",   "NO NAME FOR THIS ONE YET",      "DUMP IN NUE LAUNCHER \\ LOGS"},
};

}  // namespace

NUE_BOOTUI_API nue_result NUE_CALL nue_bootui_error_window(nue_bootui_error error, const char* what_happened, nue_bootui_window* out) {
    if (!out || int(error) < 0 || error >= NUE_BOOTUI_ERROR_COUNT) return NUE_ERR_INVALID_ARGUMENT;
    const General& g = kErrors[error];
    *out = nue_bootui_window{};
    out->struct_size = sizeof(nue_bootui_window);
    out->kind = NUE_BOOTUI_ERROR;
    out->title = g.title;
    out->line_a = (what_happened && what_happened[0]) ? what_happened : g.what;
    out->line_b = g.fix;
    out->code = g.code;
    return NUE_OK;
}
