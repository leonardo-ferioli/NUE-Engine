#include "dma.hpp"

#include "nue_legacy/machine/endian.hpp"
#include "serial.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::onchip {

namespace {

constexpr uint32_t kOn = 1u << 0, kEnded = 1u << 1, kInterrupt = 1u << 2;                                 // CHCR: DE, TE, IE
constexpr uint32_t kAllOn = 1u << 0, kNmi = 1u << 1, kWrongAddress = 1u << 2;                             // DMAOR: DME, NMIF, AE
constexpr uint32_t kDmaorBits = 0x8307, kDmaorForHolly = 0x8201;
constexpr uint32_t kAllUnits = 0x01000000, kLongestUnit = 32;

// Who asks for the next unit: CHCR bits 11 to 8.
enum Request : uint32_t { kOutside = 0, kOutsideToDevice = 2, kOutsideToMemory = 3, kItself = 4, kItselfToChip = 5, kItselfFromChip = 6, kSerialSends = 10, kSerialReceives = 11 };

constexpr uint32_t request(uint32_t chcr) { return chcr >> 8 & 0xF; }
constexpr uint32_t unit(uint32_t chcr) {                           // bytes; 0: there is no such size
    constexpr uint8_t kSizes[8] = {8, 1, 2, 4, 32, 0, 0, 0};
    return kSizes[chcr >> 4 & 7];
}
// How an address goes on after each unit. The fourth way does not exist, and stands.
constexpr uint32_t step(uint32_t way, uint32_t bytes) { return way == 1 ? bytes : way == 2 ? 0u - bytes : 0u; }
constexpr uint32_t step_from(uint32_t chcr) { return step(chcr >> 12 & 3, unit(chcr)); }
constexpr uint32_t step_to(uint32_t chcr) { return step(chcr >> 14 & 3, unit(chcr)); }

constexpr uint32_t reg_address(unsigned n, uint32_t which) { return which + n * kDmaStep; }

constexpr bool on_the_chip(uint32_t address) { return physical(address) >> 24 == 0x1F; }
constexpr bool main_memory(uint32_t address) { return physical(address) >> 26 == 3; }

}  // namespace

Dma::Dma(Wiring& wiring, machine::Device& chip, Serial& serial)
    : Block(wiring), chip_(chip), serial_(serial), channels_{Channel(*this, 0), Channel(*this, 1), Channel(*this, 2), Channel(*this, 3)} {}
Dma::~Dma() { for (Channel& c : channels_) clock().cancel(c.end); }

void Dma::reset() {
    for (unsigned n = 0; n < 4; ++n) {
        Channel& c = channels_[n];
        clock().cancel(c.end);
        c.running = false;
        c.moved = c.code_bytes = 0;
        announce(n);
    }
}

uint32_t Dma::left(unsigned n) const { return reg(n, kDmatcr0) ? reg(n, kDmatcr0) : kAllUnits; }
bool Dma::enabled(unsigned n) const {
    return (registers()[kDmaor] & (kAllOn | kNmi | kWrongAddress)) == kAllOn && (reg(n, kChcr0) & (kOn | kEnded)) == kOn;
}
uint64_t Dma::unit_ticks(unsigned n) const {
    const uint32_t bytes = unit(reg(n, kChcr0)), beats = bytes > 8 ? bytes / 8 - 1 : 0;
    return 2 * (uint64_t(wiring_.settings.dma_access) + uint64_t(beats) * wiring_.settings.dma_beat);
}

// ---------------------------------------------------------------------------------------------------- the program
uint32_t Dma::look(uint32_t address, bool) {
    if (address < kDmaor) {
        const unsigned n = (address - kSar0) / kDmaStep;
        const Channel& c = channels_[n];
        // Whoever only asks whether it is over need not have the bytes moved one unit at a time.
        if (c.running && (address != reg_address(n, kChcr0) || wiring_.now() >= c.end.when())) follow(n);
    }
    return registers()[address];
}

void Dma::write(uint32_t address, uint32_t value) {
    if (address == kDmaor) {
        for (unsigned n = 0; n < 4; ++n) follow(n);
        uint32_t& r = registers()[kDmaor];
        r = (value & ~(kNmi | kWrongAddress)) | (r & value & (kNmi | kWrongAddress));                       // these two can only be cleared
        for (unsigned n = 0; n < 4; ++n) begin(n);
        return;
    }
    const unsigned n = (address - kSar0) / kDmaStep;
    follow(n);
    uint32_t& r = registers()[address];
    r = address == reg_address(n, kChcr0) ? (value & ~kEnded) | (r & value & kEnded) : value;                   // and so can this one
    begin(n);
}

// ---------------------------------------------------------------------------------------------------- a channel
void Dma::begin(unsigned n) {
    Channel& c = channels_[n];
    if (c.running) {                                               // it was stopped in the middle, or goes on with other registers
        c.running = false;
        clock().cancel(c.end);
    }
    tell(n);
    announce(n);
    if (!enabled(n)) return;
    const uint32_t chcr = reg(n, kChcr0), who = request(chcr), where = reg_address(n, kChcr0);
    if (!unit(chcr)) return registers().refused(where, 0, "a size of the units that does not exist. Nothing is moved");
    switch (who) {
        case kItself: case kItselfToChip: case kItselfFromChip:
            if (!fits(n)) return;
            c.running = true;
            c.begin = wiring_.now();
            c.moved = 0;
            clock().at(c.end, c.begin + left(n) * unit_ticks(n));
            if (!unit_ticks(n)) follow(n);
            return;
        case kSerialSends: case kSerialReceives:
            if (fits(n)) serial_asks();
            return;
        case kOutside: case kOutsideToDevice: case kOutsideToMemory:
            if (n != 2) registers().refused(where, 1, "the channel waits to be asked from outside of the processor, and on this console only channel 2 ever is");
            return;
        default: return registers().refused(where, 2, "the channel waits for a device on the chip that asks for nothing here. Nothing is moved");
    }
}

void Dma::follow(unsigned n) {
    Channel& c = channels_[n];
    if (!c.running || moving_) return;
    const uint64_t each = unit_ticks(n), there = left(n);
    const uint64_t due = each ? (wiring_.now() - c.begin) / each - c.moved : there;
    const uint32_t units = uint32_t(std::min(due, there));
    if (units) move(n, units);
    c.moved += units;
    if (units == there) end(n);
}

void Dma::end(unsigned n) {
    Channel& c = channels_[n];
    c.running = false;
    clock().cancel(c.end);
    reg(n, kChcr0) |= kEnded;
    tell(n);
    announce(n);
}

void Dma::announce(unsigned n) {
    wiring_.line(kDma0 + n, (reg(n, kChcr0) & (kEnded | kInterrupt)) == (kEnded | kInterrupt));
    wiring_.line(kDmaError, registers()[kDmaor] & kWrongAddress);
}

bool Dma::fits(unsigned n) {
    const uint32_t low = unit(reg(n, kChcr0)) - 1;
    if (!((reg(n, kSar0) | reg(n, kDar0)) & low)) return true;
    registers().refused(reg_address(n, kChcr0), 3, "an address that is not a multiple of the size of the units. All channels stop, with an interrupt, as on the console");
    for (unsigned other = 0; other < 4; ++other) follow(other);
    registers()[kDmaor] |= kWrongAddress;
    for (unsigned other = 0; other < 4; ++other) begin(other);     // none is enabled any more
    return false;
}

// ---------------------------------------------------------------------------------------------------- the bytes
void Dma::move(unsigned n, uint32_t units) {
    moving_ = true;
    uint32_t& from = reg(n, kSar0);
    uint32_t& to = reg(n, kDar0);
    const uint32_t chcr = reg(n, kChcr0), bytes = unit(chcr), up_from = step_from(chcr), up_to = step_to(chcr);
    reg(n, kDmatcr0) = (left(n) - units) & (kAllUnits - 1);
    const bool chip = on_the_chip(from) || on_the_chip(to);
    while (units) {
        uint32_t count = 1;
        if (up_from == bytes && up_to == bytes && !chip) {
            // Many at once, up to where a page ends, as long as nobody can tell: a device sees each access as wide as a unit, and a copy to a place just behind its source repeats what it has written itself.
            constexpr uint32_t kPage = 0x1000;
            const uint32_t room = std::min(units, (kPage - std::max(from % kPage, to % kPage)) / bytes), length = room * bytes, ahead = physical(to) - physical(from);
            const bool memory = wiring_.bus.memory(physical(from), length) && wiring_.bus.memory(physical(to), length);
            if (room > 1 && (memory || bytes >= 4) && (ahead == 0 || ahead >= length)) count = room;
        }
        if (count > 1) {
            uint8_t some[0x1000];
            wiring_.bus.read_block(physical(from), some, count * bytes);
            wiring_.bus.write_block(physical(to), some, count * bytes);
        } else one(from, to, bytes);
        came(n, to, count * bytes);
        from += up_from * count;
        to += up_to * count;
        units -= count;
    }
    moving_ = false;
}

void Dma::one(uint32_t from, uint32_t to, uint32_t bytes) {
    uint8_t some[kLongestUnit];
    const auto read = [&](uint32_t at, uint32_t width) { return on_the_chip(at) ? chip_.read(at, width) : wiring_.bus.read(physical(at), width); };
    const auto write = [&](uint32_t at, uint64_t value, uint32_t width) { on_the_chip(at) ? chip_.write(at, value, width) : wiring_.bus.write(physical(at), value, width); };
    if (bytes <= 4) return write(to, read(from, bytes), bytes);
    // Longer ones go as a burst, or in words when one of the two is a register.
    if (on_the_chip(from)) for (uint32_t i = 0; i < bytes; i += 4) machine::store_le(some + i, uint32_t(read(from + i, 4)));
    else wiring_.bus.read_block(physical(from), some, bytes);
    if (on_the_chip(to)) for (uint32_t i = 0; i < bytes; i += 4) write(to + i, machine::load_le<uint32_t>(some + i), 4);
    else wiring_.bus.write_block(physical(to), some, bytes);
}

// From the lowest byte to the highest that came, whichever way the channel went.
void Dma::came(unsigned n, uint32_t address, uint32_t bytes) {
    if (!main_memory(address)) return;
    Channel& c = channels_[n];
    const uint32_t at = physical(address);
    if (!c.code_bytes) { c.code_first = at; c.code_bytes = bytes; return; }
    const uint32_t first = std::min(c.code_first, at), last = std::max(c.code_first + c.code_bytes, at + bytes);
    c.code_first = first;
    c.code_bytes = last - first;
}
void Dma::tell(unsigned n) {
    Channel& c = channels_[n];
    if (c.code_bytes) wiring_.bus.wrote_code(c.code_first, c.code_bytes);
    c.code_bytes = 0;
}

// ---------------------------------------------------------------------------------------------------- the serial port asks
void Dma::serial_asks() {
    if (moving_) return;
    for (unsigned n = 0; n < 4; ++n) {
        const uint32_t who = request(reg(n, kChcr0));
        if (who != kSerialSends && who != kSerialReceives) continue;
        const bool receives = who == kSerialReceives;
        while (enabled(n) && unit(reg(n, kChcr0)) && (receives ? serial_.has_byte() : serial_.wants_byte())) {
            const bool last = left(n) == 1;
            move(n, 1);
            moving_ = true;                                        // the port tells what has changed, and that is for later
            serial_.served(receives);
            moving_ = false;
            if (last) end(n);
        }
    }
}

// ---------------------------------------------------------------------------------------------------- channel 2, for Holly
bool Dma::open() const { return (registers()[kDmaor] & kDmaorBits) == kDmaorForHolly && enabled(2) && !channels_[2].running; }
uint32_t Dma::source() const { return physical(reg(2, kSar0)); }
void Dma::finished(uint32_t bytes) {
    reg(2, kSar0) += bytes;
    reg(2, kDmatcr0) = 0;
    end(2);
}

}  // namespace nue::legacy::dreamcast::system::onchip
