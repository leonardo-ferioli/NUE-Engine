// What a program written without the SDK does when the chip interrupts it, access by access: the routines of nxdk's pbkit (lib/pbkit/pbkit.c at
// 112f0f4a52076a6db1f8f67c6ca7b118cc9341e9, MIT, src/legacy/xbox/licenses/nxdk-pbkit-MIT.txt), rewritten over the registers of a chip in a test. Where the original prints
// an error and stands still, `errors` counts; where it would wait for ever, `stuck` is set.
#pragma once
#include "chip_guest.hpp"

#include <array>
#include <chrono>
#include <thread>

namespace xbox_test {

class PbkitInterrupts {
public:
    PbkitInterrupts(TestMachine& machine, nue::legacy::xbox::gfx::Nv2a& chip) : machine_(machine), chip_(chip) {}

    unsigned switches = 0, outer = 0, noise = 0, finished = 0, blanks = 0, errors = 0;     // contexts brought in; registers written, frames finished on the pushbuffer's request
    bool stuck = false;

    // The program's accesses. A processor takes an interrupt between any two instructions: here behind every store, and in every wait.
    uint32_t r(uint32_t at) { return chip_.read(at, 4); }
    uint8_t r8(uint32_t at) { return uint8_t(chip_.read(at, 1)); }
    void w(uint32_t at, uint32_t value) { chip_.write(at, 4, value); interrupts(); }
    void w8(uint32_t at, uint8_t value) { chip_.write(at, 1, value); interrupts(); }

    template <class F> void wait(F until) {
        const auto start = std::chrono::steady_clock::now();
        while (!until()) {
            interrupts();
            if (std::chrono::steady_clock::now() - start > std::chrono::seconds(20)) { stuck = true; return; }
            std::this_thread::yield();
        }
    }

    // The line of the chip at the interrupt controller. The routine takes the picture's address at once and leaves the rest to a deferred call, with the line switched off.
    void interrupts() {
        if (inside_) return;
        inside_ = true;
        for (unsigned n = 0; machine_.line(nue::legacy::xbox::kIrqGfx); ++n) {
            if (n == 10000) { stuck = true; break; }
            if ((r(0x100) & kBlank) && ready_[shown_]) w(0x600800, buffers[order_[shown_]]);
            w(0x140, 0);
            deferred();
        }
        inside_ = false;
    }

protected:
    static constexpr uint32_t kFifoBit = 1u << 8, kGraphBit = 1u << 12, kVideoBit = 1u << 16, kTimerBit = 1u << 20, kBlank = 1u << 24;
    static constexpr int kNone = -1;

    // Until the graphics engine is at rest. Inside the routine, where nothing interrupts, it looks after the chip itself. The original does so everywhere, and may then deal
    // with an interrupt that its routine has just dealt with; outside, this one leaves it to the routine.
    void wait_graphics() {
        wait([&] {
            if (!r(0x400700)) return true;
            const uint32_t status = inside_ ? r(0x100) : 0;
            if (status & kGraphBit) graphics();
            if (status & kBlank) blank();
            return false;
        });
    }

    uint32_t graphics() {
        w(0x400720, 0);
        uint32_t status = r(0x400100);
        const uint32_t trapped = r(0x400704), source = r(0x400108);
        constexpr uint32_t kIllegalMethod = 0x40, kNotify = 1, kSwitch = 0x1000, kError = 0x100000;
        if (status & kSwitch) {
            w(0x400100, kSwitch);
            wait([&] { return !r(0x400700); });
            ++switches;
            load_context(int(trapped >> 20 & 0x1F));
        }
        if (status & 0x10) w(0x400100, 0x10);
        if ((status & (kNotify | kError)) && (source & kIllegalMethod)) w(0x400100, status & kNotify ? 0xFFF00001 : kError);
        status = r(0x400100);
        if (status) {
            w(0x400100, kSwitch);
            if (source && !(source & kIllegalMethod) && (status & (kNotify | kError))) {
                const uint32_t which = r(0x400708);
                if ((trapped & 0x1FFC) == 0x100) {
                    w(0x400100, kError);
                    subprogram(which, r(0x401A88), r(0x40186C));
                } else {
                    ++errors;
                }
            }
        }
        w(0x400720, 1);
        return r(0x400100);
    }

    void load_context(int channel) {
        if (r(0x400100)) graphics();
        const uint32_t access = r(0x400720);
        w(0x400720, 0);
        wait_graphics();
        if (channel != loaded_ && loaded_ != kNone) {
            w(0x400784, context_ & 0xFFFF);
            w(0x400788, 2);
            wait_graphics();
            w(0x400144, 0x10000000);
        }
        loaded_ = channel;
        if (channel == kNone) {
            w(0x400144, 0x10000100);
            w(0x400764, 0x08000000);
            w(0x400720, access | 1);
            return;
        }
        w(0x400080, 0x00070000);                                    // the vertex engine's states, reset and let go
        r(0x400080);
        w(0x400080, 0);
        r(0x400080);
        w(0x400750, 0x3D << 16);
        for (int n = 0; n < 15; ++n) w(0x400754, 0);
        w(0x400084, r(0x400084) | 0x01000000);
        w(0x400148, uint32_t(channel) << 24);
        w(0x400784, context_ & 0xFFFF);
        w(0x400788, 1);
        wait_graphics();
        w(0x400148, (r(0x400148) & ~0x1F000000u) | uint32_t(channel) << 24);
        w(0x400144, 0x10010100);
        w(0x400764, r(0x400764) & 0xCFFFFFFF);
    }

    // The pushbuffer's calls into the program: a number as the parameter of NOP, two values through the clear registers.
    void subprogram(uint32_t which, uint32_t a, uint32_t b) {
        switch (which) {
            case 0xB2A: ++outer; w(a, b); return;
            case 0xBAA:
                ++noise;
                w(0x400750, 0xE0 << 16 | 0x50); w(0x400754, a);
                w(0x400750, 0xDF << 16 | 0x08); w(0x400754, a);
                return;
            case 0xFAB:
                ++finished;
                order_[next_] = a % 3;
                ready_[next_] = true;
                next_ = (next_ + 1) % 3;
                return;
            default: ++errors; return;
        }
    }

    uint32_t fifo() {
        const uint32_t before = r(0x2100);
        if (before & 0x00100000) w(0x2100, 0x00100000);
        if (before & 0x01000000) w(0x2100, 0x01000000);
        const uint32_t status = r(0x2100);
        if (status & 1) { ++errors; w(0x2100, 1); }                 // a method that the cache could not give to anybody: this chip never says so
        if (status & 0x1000) {
            ++errors;
            w(0x2100, 0x1000);
            w(0x3228, 0);
            if (r(0x3240) != r(0x3244)) w(0x3244, r(0x3244) + 4);
        }
        if (status & 0x10000) w(0x2100, 0x10000);
        if ((r(0x3220) & 0x10) && (r8(0x3214) & 0x10)) {
            wait([&] { return !(r8(0x2500) & 0x10); });
            w(0x3220, r(0x3220) & 0xFFFFEFFF);
        }
        if (!r(0x2100)) { w(0x3250, 1); w(0x2500, 1); }
        return r(0x2100) | (r(0x2080) & 1);
    }

    void blank() {
        const uint8_t index = r8(0x6013D4);
        ++blanks;
        if (ready_[shown_] && (r(0x600800) & 0x03FFFFFF) == buffers[order_[shown_]]) {
            ready_[shown_] = false;
            w(0x40071C, r(0x40071C) | 2);
            shown_ = (shown_ + 1) % 3;
        }
        wait([&] { w(0x600100, 1); return !(r(0x100) & kBlank); });
        w8(0x6013D4, index);
    }

    void deferred() {
        for (uint32_t more = 1; more && !stuck;) {
            more = 0;
            const uint32_t status = r(0x100);
            if (status & kTimerBit) { w(0x9100, 1); more = r(0x9100); }
            if (status & kBlank) blank();
            if (status & kGraphBit) more |= graphics();
            if ((r8(0x2080) & 1) || (status & kFifoBit)) more |= fifo();
            if ((r8(0x8100) & 1) || (status & kVideoBit)) w(0x8100, 1);
        }
        w(0x140, 1);
    }

public:
    std::array<uint32_t, 3> buffers{};                              // the pictures that take turns on the display

protected:
    TestMachine& machine_;
    nue::legacy::xbox::gfx::Nv2a& chip_;
    uint32_t context_ = 0;                                          // where the context of channel 0 lies in instance memory, in units of 16 bytes
    int loaded_ = kNone;

private:
    std::array<uint32_t, 3> order_{};
    std::array<bool, 3> ready_{};
    uint32_t next_ = 0, shown_ = 0;
    bool inside_ = false;
};

}  // namespace xbox_test
