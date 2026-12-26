// Where the beam of the PlayStation's picture is, computed from guest time. The GPU (ps1/gfx) chooses the mode and reads line and field for its status word; the timers (ps1/system) count its blanks; the
// interrupt of the vertical blank comes from here. Implemented in ps1/system/timers; the GPU only needs the interface, so its tests make their own.
#pragma once

#include "nue_legacy/ps1/ps1.hpp"

#include <functional>

namespace nue::legacy::ps1 {

class VideoTiming {
public:
    virtual ~VideoTiming() = default;
    // GP1(08h). `dot_divider`: video cycles for each pixel of the mode, 10, 8, 5, 4 or 7.
    virtual void set_mode(bool pal, bool interlaced, unsigned dot_divider) = 0;
    virtual void set_vertical_range(uint32_t first, uint32_t last) = 0;                       // GP1(07h): the blank is outside of it
    virtual bool pal() const = 0;
    virtual unsigned dot_divider() const = 0;
    virtual uint32_t line() const = 0;                                                        // scanline now, 0 to 262 or 313
    virtual bool in_vertical_blank() const = 0;
    virtual bool in_horizontal_blank() const = 0;
    virtual bool odd_field() const = 0;                                                       // changes with every vertical blank when interlaced
    // Called at the start of every vertical blank, on the guest's thread, after kIrqVBlank was raised: the GPU shows its picture, and the program holds guest time back to the host's here.
    std::function<void()> vertical_blank;
};

}  // namespace nue::legacy::ps1
