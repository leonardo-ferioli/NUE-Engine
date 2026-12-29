// Which part of the chip answers at which address, and how narrow or wide the program may ask.
#include "nue_legacy/dreamcast/system/onchip.hpp"

#include "clocks.hpp"
#include "dma.hpp"
#include "interrupt_levels.hpp"
#include "part.hpp"
#include "performance.hpp"
#include "pins.hpp"
#include "processor.hpp"
#include "refresh.hpp"
#include "registers.hpp"
#include "serial.hpp"
#include "timers.hpp"
#include "watchdog.hpp"

#include <array>
#include <utility>

namespace nue::legacy::dreamcast::system {

using onchip::Block;
using onchip::Part;
using onchip::Register;
using onchip::Registers;
using onchip::Use;

struct OnChip::Parts {
    Parts(OnChip& chip, machine::Bus& bus, const OnChipSettings& settings)
        : wiring(bus, settings), processor(wiring), performance(wiring), refresh(wiring), pins(wiring), clocks(wiring), watchdog(wiring), levels(wiring), timers(wiring), serial(wiring), dma(wiring, chip, serial) {
        blocks[size_t(Part::processor)] = &processor;
        blocks[size_t(Part::performance)] = &performance;
        blocks[size_t(Part::refresh)] = &refresh;
        blocks[size_t(Part::pins)] = &pins;
        blocks[size_t(Part::dma)] = &dma;
        blocks[size_t(Part::clocks)] = &clocks;
        blocks[size_t(Part::watchdog)] = &watchdog;
        blocks[size_t(Part::interrupts)] = &levels;
        blocks[size_t(Part::timers)] = &timers;
        blocks[size_t(Part::serial)] = &serial;
        serial.asks = [this] { dma.serial_asks(); };
    }
    Block& of(const Register& r) { return *blocks[size_t(r.part)]; }

    onchip::Wiring wiring;
    onchip::Processor processor;
    onchip::Performance performance;
    onchip::Refresh refresh;
    onchip::Pins pins;
    onchip::Clocks clocks;
    onchip::Watchdog watchdog;
    onchip::InterruptLevels levels;
    onchip::Timers timers;
    onchip::Serial serial;
    onchip::Dma dma;
    std::array<Block*, size_t(Part::kCount)> blocks{};
};

OnChip::OnChip(machine::Bus& bus, const OnChipSettings& settings) : parts_(std::make_unique<Parts>(*this, bus, settings)) { reset(); }
OnChip::~OnChip() = default;

void OnChip::on_cache_control(std::function<void(uint32_t)> action) { parts_->wiring.cache_control = std::move(action); }
void OnChip::on_queue_target(std::function<void(unsigned, uint32_t)> action) { parts_->wiring.queue_target = std::move(action); }
void OnChip::on_watchdog_reset(std::function<void(bool)> action) { parts_->wiring.watchdog_reset = std::move(action); }
void OnChip::set_cable(VideoCable cable) { parts_->wiring.settings.cable = cable; }
machine::SerialPort& OnChip::serial() { return parts_->serial; }
void OnChip::set_interrupt_event(uint32_t code) { parts_->wiring.registers[onchip::kIntevt] = code; }

void OnChip::reset() {
    parts_->wiring.registers.reset();
    for (Block* block : parts_->blocks) if (block) block->reset();
}

namespace {
// The bits of the `bytes` bytes that begin `low` bytes into a register.
constexpr uint32_t lane(unsigned low, unsigned bytes) { return (bytes >= 4 ? 0xFFFFFFFFu : (1u << 8 * bytes) - 1) << 8 * low; }
constexpr uint32_t kTop = 0xE0000000;                              // the three bits that are missing when a register is seen at 0x1F......
}  // namespace

uint64_t OnChip::read(uint32_t address, unsigned bytes) {
    Parts& p = *parts_;
    address |= kTop;
    const unsigned low = address & 3;
    const Register* r = p.wiring.registers.find(address & ~3u);
    if (!r || low >= r->bytes) {
        p.wiring.registers.nobody(address, false, 0, bytes);
        return 0;
    }
    const uint32_t value = r->use == Use::action ? p.of(*r).look(r->address, true) : p.wiring.registers[r->address];
    return (value & lane(low, bytes)) >> 8 * low;
}

void OnChip::write(uint32_t address, uint64_t value, unsigned bytes) {
    Parts& p = *parts_;
    Registers& registers = p.wiring.registers;
    address |= kTop;
    const unsigned low = address & 3;
    const Register* r = registers.find(address & ~3u);
    if (!r || low >= r->bytes) return registers.nobody(address, true, uint32_t(value), bytes);
    uint32_t whole = uint32_t(value) << 8 * low;
    if (low || bytes < r->bytes) {                                 // part of it: the rest stays
        const uint32_t before = r->use == Use::action ? p.of(*r).look(r->address, false) : registers[r->address];
        whole = (whole & lane(low, bytes)) | (before & ~lane(low, bytes));
    }
    if (r->use == Use::shown) return registers.only_shown(r->address, whole);
    whole = Registers::cut(*r, whole);
    if (r->use == Use::action) return p.of(*r).write(r->address, whole);
    if (r->use == Use::idle) registers.idle(*r, whole);
    registers[r->address] = whole;
}

void OnChip::raise(unsigned line) { parts_->levels.raise(line); }
void OnChip::lower(unsigned line) { parts_->levels.lower(line); }
sh::Interrupt OnChip::pending() { return parts_->levels.pending(); }

bool OnChip::open() const { return parts_->dma.open(); }
uint32_t OnChip::source() const { return parts_->dma.source(); }
void OnChip::finished(uint32_t bytes) { parts_->dma.finished(bytes); }

}  // namespace nue::legacy::dreamcast::system
