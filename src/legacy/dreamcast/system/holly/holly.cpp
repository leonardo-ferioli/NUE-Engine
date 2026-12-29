// The addresses, and which part each of them belongs to.
#include "nue_legacy/dreamcast/system/holly.hpp"

#include "channel2.hpp"
#include "disc.hpp"
#include "events.hpp"
#include "g2.hpp"
#include "maple.hpp"
#include "power_vr.hpp"
#include "registers.hpp"
#include "sort.hpp"
#include "transfer.hpp"

#include <utility>

namespace nue::legacy::dreamcast::system {

using namespace holly;

struct Holly::Parts {
    Parts(machine::Bus& bus, const HollySettings& settings)
        : wiring(bus, settings), events(wiring), channel2(wiring), sort(wiring), maple(wiring), disc(wiring), g2{{wiring, 0}, {wiring, 1}, {wiring, 2}, {wiring, 3}}, power_vr(wiring) {}

    Wiring wiring;
    Events events;
    Channel2 channel2;
    Sort sort;
    Maple maple;
    Disc disc;
    G2Channel g2[4];
    PowerVr power_vr;
    std::function<void()> on_reset;

    void start_state();
    void show(uint32_t address);
    uint32_t read(uint32_t address);
    void write(uint32_t address, uint32_t value);
    void act(uint32_t address, uint32_t value);
};

void Holly::Parts::start_state() {
    Registers& r = wiring.registers;
    r.reset();
    r[kSbRev] = wiring.settings.revision;
    r[kG1Sysm] = wiring.settings.system_mode;
    for (const uint32_t window : {kMdApro, kGdApro, kG2Apro, kPdApro}) r[window] = wiring.settings.open_memory & 0x7F7Fu;
}

// Registers that count are brought up to date when somebody looks at them.
void Holly::Parts::show(uint32_t address) {
    if (address == kC2dStat || address == kC2dLen) channel2.show();
    else if (address == kGdStard || address == kGdLend) disc.show();
    else if (address >= kAdStagd && address < kAdStagd + 4 * kG2CounterStep) g2[(address - kAdStagd) / kG2CounterStep].show();
    else if (address >= kPdStapd && address <= kPdLend) power_vr.show();
}

uint32_t Holly::Parts::read(uint32_t address) {
    if (address == kIstNrm) return events.happened();
    if (address >= kAdStag && address < kG2Id && address % kG2Step == kAdSusp % kG2Step) return g2[(address - kAdStag) / kG2Step].suspended();
    show(address);
    return wiring.registers.read(address);
}

void Holly::Parts::write(uint32_t address, uint32_t value) {
    const Register* r = wiring.registers.find(address);
    if (r && r->use == Use::action) return act(address, value);
    wiring.registers.write(address, value);
    // A mask may let something in that waits already.
    if (address >= kIml2Nrm && address <= kIml6Err && events.pending().level) wiring.bus.clock().attention();
}

void Holly::Parts::act(uint32_t address, uint32_t value) {
    switch (address) {
        case kC2dSt: return channel2.start(value);
        case kSdSt: return sort.start(value);
        case kIstNrm: case kIstExt: case kIstErr: return events.acknowledge(address, value);
        case kMdEn: return maple.enable(value);
        case kMdSt: return maple.start(value);
        case kMshtcl: return maple.allow_again(value);
        case kGdEn: return disc.enable(value);
        case kGdSt: return disc.start(value);
        case kPdEn: return power_vr.enable(value);
        case kPdSt: return power_vr.start(value);
        case kSfRes:
            if ((value & 0xFFFF) != 0x7611) return wiring.registers.refused(address, 0, "it is not the word for a reset");
            if (!on_reset) return wiring.registers.refused(address, 1, "it asks for a reset of the console, and nobody does it (Holly::on_reset)");
            return on_reset();
        default: return g2[(address - kAdStag) / kG2Step].write(address, value);                // the only ones left
    }
}

Holly::Holly(machine::Bus& bus, const HollySettings& settings) : parts_(std::make_unique<Parts>(bus, settings)) { parts_->start_state(); }
Holly::~Holly() = default;

void Holly::set_channel2(DmaChannel2* channel) { parts_->wiring.channel2 = channel; }
void Holly::set_maple(MapleBus* controllers) { parts_->wiring.maple = controllers; }
void Holly::set_gd(GdData* drive) { parts_->wiring.gd = drive; }
void Holly::on_reset(std::function<void()> action) { parts_->on_reset = std::move(action); }

void Holly::reset() {
    parts_->channel2.reset();
    parts_->sort.reset();
    parts_->maple.reset();
    parts_->disc.reset();
    for (G2Channel& channel : parts_->g2) channel.reset();
    parts_->power_vr.reset();
    parts_->events.reset();
    parts_->start_state();
}

bool Holly::texture_in_frame_order(unsigned which) const { return parts_->wiring.registers[which & 1 ? kLmMode1 : kLmMode0] & 1; }

// All registers have 32 bits. A narrower access gets its part of them; one that writes leaves the others as they are, and in a register where a one bit does something, it writes zeros there.
uint64_t Holly::read(uint32_t address, unsigned bytes) {
    const uint32_t low = address & 0xFFFF;
    if (low < kFirst || low >= kEnd) return 0;                     // the map does not send these here
    const uint32_t value = parts_->read(low & ~3u) >> 8 * (address & 3);
    return bytes >= 4 ? value : value & ((1u << 8 * bytes) - 1);
}

void Holly::write(uint32_t address, uint64_t value, unsigned bytes) {
    const uint32_t low = address & 0xFFFF;
    if (low < kFirst || low >= kEnd) return;
    uint32_t v = uint32_t(value);
    if (bytes < 4) {
        const uint32_t shift = 8 * (address & 3), mask = ((1u << 8 * bytes) - 1) << shift;
        v = v << shift & mask;
        const Register* r = parts_->wiring.registers.find(low & ~3u);
        if (r && r->use == Use::kept) v |= parts_->wiring.registers[low & ~3u] & ~mask;
    }
    parts_->write(low & ~3u, v);
}

void Holly::raise(unsigned line) {
    if (line >= 96) return;                                        // of the processor's chip
    Parts& p = *parts_;
    p.events.raise(line);
    if (line < 64) {
        const bool external = line >= 32;
        const uint32_t bit = 1u << (line & 31);
        if (p.wiring.registers[external ? kG2dtExt : kG2dtNrm] & bit) for (G2Channel& channel : p.g2) channel.event();
        if (p.wiring.registers[external ? kPdtExt : kPdtNrm] & bit) p.power_vr.event();
    }
    if (line == kVBlankOut) p.maple.blank_over();
    if (line == kGdRom) p.disc.drive_is_ready();
}

void Holly::lower(unsigned line) { parts_->events.lower(line); }
sh::Interrupt Holly::pending() { return parts_->events.pending(); }

}  // namespace nue::legacy::dreamcast::system
