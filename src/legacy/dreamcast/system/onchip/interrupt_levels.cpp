#include "interrupt_levels.hpp"

namespace nue::legacy::dreamcast::system::onchip {

namespace {

// In the order in which the hardware serves them when their levels are the same. Codes as KallistiOS lists them (arch/irq.h).
constexpr struct { uint8_t line; uint8_t shift; uint32_t levels; uint16_t code; } kSources[] = {
    {kDma0, 8, kIprc, 0x640}, {kDma1, 8, kIprc, 0x660}, {kDma2, 8, kIprc, 0x680}, {kDma3, 8, kIprc, 0x6A0}, {kDmaError, 8, kIprc, 0x6C0},
    {kTimer0, 12, kIpra, 0x400}, {kTimer1, 8, kIpra, 0x420}, {kTimer2, 4, kIpra, 0x440},
    {kSerialError, 4, kIprc, 0x700}, {kSerialReceive, 4, kIprc, 0x720}, {kSerialBreak, 4, kIprc, 0x740}, {kSerialSend, 4, kIprc, 0x760},
    {kWatchdog, 12, kIprb, 0x560},
};

constexpr uint32_t kFourLines = 1u << 7;                           // ICR.IRLM

}  // namespace

void InterruptLevels::raise(unsigned line) { if (line >= kFirstLine && line < kLinesEnd) up_ |= 1u << (line - kFirstLine); }
void InterruptLevels::lower(unsigned line) { if (line >= kFirstLine && line < kLinesEnd) up_ &= ~(1u << (line - kFirstLine)); }

sh::Interrupt InterruptLevels::pending() const {
    sh::Interrupt most;
    if (!up_) return most;
    for (const auto& s : kSources) {
        if (!(up_ >> (s.line - kFirstLine) & 1)) continue;
        const unsigned level = registers()[s.levels] >> s.shift & 0xF;
        if (level > most.level) most = {level, s.code, s.line};
    }
    return most;
}

void InterruptLevels::write(uint32_t address, uint32_t value) {
    registers()[address] = value;
    if (address == kIcr) {
        if (value & kFourLines) registers().refused(kIcr, 0, "the program takes the wires from Holly as four lines of their own. They stay one number, the level");
        return;
    }
    if (pending().level) clock().attention();                      // it may have been waiting for this
}

}  // namespace nue::legacy::dreamcast::system::onchip
