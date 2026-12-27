// The Saturn around a device in a test: machine::test::TestBus with this console's bus, and the time of the picture without the module that keeps it. Work memory is at 0x06000000, big-endian.
//
//   SaturnTestBus bus;  TestRaster raster(bus);
//   Vdp1 vdp1(bus, raster);
//   raster.frame_done();                                   to the end of the frame, line by line, with its time and its listeners
#pragma once

#include "machine/support/test_bus.hpp"
#include "nue_legacy/saturn/saturn.hpp"

namespace nue::legacy::saturn::test {

class SaturnTestBus final : public machine::test::BasicTestBus<saturn::Bus> {
public:
    explicit SaturnTestBus(uint32_t memory_bytes = kRamBytes, uint32_t memory_begin = kHighRam) : BasicTestBus(memory_bytes, memory_begin, true) {}
    unsigned processor = 0;                                 // whose access it is
    unsigned cpu() const override { return processor; }
};

// 263 lines, 313 for PAL, visible ones first. set_mode() counts from the next frame on, as on the console. It raises no interrupt: that is the business of system/raster.
class TestRaster final : public Raster {
public:
    explicit TestRaster(machine::Bus& bus) : bus_(bus) {}
    Mode mode, wanted;
    bool is_pal = false, odd = false;

    // One line with its time: its start, the visible dots, the horizontal blank.
    void step() {
        if (line_ == 0) mode = wanted;
        for (RasterListener* l : listeners_) l->line_begins(line_);
        if (line_ == mode.lines) for (RasterListener* l : listeners_) l->vblank_in();
        if (line_ == total() - 1) for (RasterListener* l : listeners_) l->vblank_out();
        const uint32_t visible = cycles_per_line() * 3 / 4;
        spend(visible);
        blank_ = true;
        for (RasterListener* l : listeners_) l->hblank_in(line_);
        spend(cycles_per_line() - visible);
        blank_ = false;
        if (++line_ == total()) { line_ = 0; ++frame_; odd = mode.interlaced && !odd; }
    }
    void lines(unsigned n) { while (n--) step(); }
    void until(unsigned line) { while (line_ != line) step(); }                            // to the start of that line, which has not begun
    void frame_done() { do step(); while (line_ != 0); }                                   // to the end of the present frame
    unsigned total() const { return is_pal ? 313 : 263; }

    void add(RasterListener& listener) override { listeners_.push_back(&listener); }
    void set_mode(const Mode& m) override { wanted = m; }
    bool pal() const override { return is_pal; }
    uint32_t clock() const override { return is_pal ? (mode.wide ? 28437500 : 26687500) : mode.wide ? 28636360 : 26874100; }
    uint32_t cycles_per_line() const override { return mode.wide ? 1820 : 1708; }
    unsigned line() override { return line_; }
    unsigned dot() override { return blank_ ? (mode.wide ? 352 : 320) : 0; }
    bool in_vblank() override { return line_ >= mode.lines; }
    bool in_hblank() override { return blank_; }
    bool odd_field() const override { return odd || !mode.interlaced; }
    uint64_t frame() const override { return frame_; }

private:
    void spend(uint32_t cycles) {                                  // events on the way run at their time
        machine::Clock& clock = bus_.clock();
        const uint64_t end = clock.now() + cycles;
        while (clock.next() <= end) clock.skip();
        if (clock.now() < end) clock.spend(end - clock.now());
    }
    machine::Bus& bus_;
    std::vector<RasterListener*> listeners_;
    unsigned line_ = 0;
    uint64_t frame_ = 0;
    bool blank_ = false;
};

}  // namespace nue::legacy::saturn::test
