// The display side of the chip: vertical blanks in the console's time, the raster line between them, and the picture that goes to the renderer.
#pragma once
#include "kelvin/state.hpp"

#include <mutex>

namespace nue::legacy::xbox::gfx {

struct Chip;

// Everything here is called on the processor's thread, but for deliver(), which runs where the FIFO runs.
class Display {
public:
    explicit Display(Chip& chip) : chip_(chip) {}
    void start();
    void set_mode(uint32_t width, uint32_t height, uint32_t pitch, uint32_t format);
    void set_refresh(uint32_t hertz);

    // What changes the picture. The first change after a blank began is shown at once, which is when the game's blank routine stores the new address; of more of them the last one is
    // seen, with the first line behind the next blank.
    void store_address(bool changed);                               // PCRTC's start address was written
    void flipped();                                                 // the game counted a flip as taken; the store of the address, if there is one, shows it
    void overlay_changed() { show(); }

    uint32_t line() const;                                          // the raster line now; the picture's lines come first, then the blank
    bool in_blank() const;

private:
    void schedule();
    void blank();
    void first_line();
    void show();
    void give();
    void deliver();
    Picture picture() const;
    uint32_t total_lines() const;
    uint64_t time_of(uint64_t number) const { return origin_ + number * 1000000000ull / refresh_; }

    Chip& chip_;
    uint32_t width_ = 0, height_ = 0, pitch_ = 0, format_ = 0x12, refresh_ = 60;
    uint64_t origin_ = 0, number_ = 0;                              // blanks since the origin
    uint32_t serial_ = 0;                                           // of the call that is on its way
    bool shown_ = false, dirty_ = false;                            // since the last blank: a picture was given to the renderer; there is another one
    uint32_t quiet_ = 0;                                            // blanks without any change
    std::mutex m_;
    bool waiting_ = false;                                          // `next_` has not been taken yet
    Picture next_;
};

}  // namespace nue::legacy::xbox::gfx
