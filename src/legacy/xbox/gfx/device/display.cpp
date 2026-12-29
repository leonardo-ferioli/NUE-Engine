#include "device/display.hpp"

#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// So many blanks without a flip, and the picture is shown again and again: a program that draws into the buffer on the display, with the processor or the chip, tells nobody.
constexpr uint32_t kQuiet = 6;

}  // namespace

void Display::start() {
    origin_ = chip_.host.now();
    number_ = 0;
    schedule();
}

void Display::set_refresh(uint32_t hertz) {
    refresh_ = hertz ? hertz : 60;
    start();
}

void Display::set_mode(uint32_t width, uint32_t height, uint32_t pitch, uint32_t format) {
    width_ = width; height_ = height; pitch_ = pitch; format_ = format;
    const uint32_t pixel = format == 0x12 || format == 0x1E ? 4 : 2;
    pramdac_mode(chip_, width, height, total_lines());
    chip_.vga.mode(width, height, pitch, pixel, total_lines());
    dirty_ = true;                                                  // for the next picture: the kernel stores the address behind this
}

// ---- time

// Of the whole frame, blank included: what the televisions of the two refresh rates had, or what a mode needs.
uint32_t Display::total_lines() const {
    const uint32_t lines = refresh_ == 50 ? 625 : 525, height = height_ ? height_ : 480;
    return lines > height ? lines : height + height / 24;           // 720 lines of 750, 1080 of 1125
}

uint32_t Display::line() const {
    const uint32_t total = total_lines(), height = height_ ? height_ : 480;
    const uint64_t now = chip_.host.now(), last = time_of(number_), into = now > last ? now - last : 0;
    return uint32_t((height + into * refresh_ * total / 1000000000ull) % total);        // the blank begins behind the last line of the picture
}

bool Display::in_blank() const { return line() >= (height_ ? height_ : 480); }

void Display::schedule() {
    const uint64_t now = chip_.host.now();
    // A machine that stood still for long does not get all the blanks it missed one after the other.
    if (now > time_of(number_ + 5)) number_ = (now - origin_) * refresh_ / 1000000000ull;
    chip_.later(time_of(number_ + 1), [this, serial = ++serial_] { if (serial == serial_) blank(); });
}

void Display::blank() {
    ++number_;
    shown_ = false;
    pvideo_blank(chip_);
    chip_.raise(chip_.pcrtc, 1);
    schedule();
    const uint32_t total = total_lines(), height = height_ ? height_ : 480;
    chip_.later(chip_.host.now() + 1000000000ull * (total - height) / total / refresh_, [this, serial = serial_] { if (serial == serial_) first_line(); });
}

// The blank is over. Only now goes out what waited since the picture before: the game's routine had the blank to store a newer address, which is seen in its place. Given at the
// blank itself, the older one would push the newer one to the next blank, and every one after it.
void Display::first_line() {
    if (shown_) return;
    if (dirty_) show();
    else if (quiet_ >= kQuiet) give();
    else ++quiet_;
}

// ---- the picture

void Display::store_address(bool changed) { if (changed) show(); else flipped(); }

void Display::flipped() {
    if (!shown_ || quiet_ >= kQuiet) dirty_ = true;                 // the store of the address has shown it already, unless what was shown is only the quiet picture
    quiet_ = 0;
}

void Display::show() {
    quiet_ = 0;
    dirty_ = shown_;                                                // one picture per blank: another one waits until the next is over
    if (!shown_) give();
}

void Display::give() {
    if (!width_ || !height_) return;
    shown_ = true;
    bool first;
    {
        std::lock_guard<std::mutex> lock(m_);
        next_ = picture();
        first = !waiting_;
        waiting_ = true;
    }
    if (first) chip_.fifo.post([this] { deliver(); });              // otherwise the renderer is late, and shows the newest one when it gets there
}

void Display::deliver() {
    Picture picture;
    {
        std::lock_guard<std::mutex> lock(m_);
        picture = next_;
        waiting_ = false;
    }
    chip_.renderer.present(picture);
}

Picture Display::picture() const {
    Picture p;
    p.address = chip_.pcrtc.get(kCrtcStart) & 0x07FFFFFF;
    p.pitch = pitch_;
    p.width = width_;
    p.height = height_;
    p.format = format_;
    p.overlay = pvideo_overlay(chip_);
    return p;
}

}  // namespace nue::legacy::xbox::gfx
