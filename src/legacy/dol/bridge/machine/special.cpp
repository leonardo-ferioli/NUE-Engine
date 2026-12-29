// The special purpose registers that have no field in the context. README.md has the table of what each one does.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

namespace nue::legacy::dol::bridge {
namespace {

// THRM1, THRM2: a threshold and the answer of the sensor. THRM3 turns the unit on.
constexpr uint32_t kThermAbove = 0x80000000, kThermDone = 0x40000000, kThermBelowWanted = 0x4, kThermValid = 0x1, kThermOn = 0x1;
constexpr uint32_t kTemperature = 40;                       // degrees Celsius; games ask only out of curiosity

// Registers that keep what is written to them and do nothing else here.
bool kept(uint32_t n) {
    if ((n >= kIbat0u && n <= kDbat3l) || (n >= kIbat4u && n <= kDbat7l) || (n >= kMmcr0 && n <= kPmc4) || (n >= kEcid0 && n <= kEcid2)) return true;
    switch (n) {
        case kDsisr: case kDar: case kSdr1: case kEar: case kPvr: case kWpar: case kDmau: case kDmal: case kHid0: case kHid1: case kIabr: case kHid4: case kDabr: case kL2cr:
        case kIctc: case kThrm1: case kThrm2: case kThrm3: return true;
        default: return false;
    }
}

}  // namespace

uint32_t GuestImpl::thermometer(uint32_t threshold) const {
    if (!(threshold & kThermValid) || !(spr_[kThrm3] & kThermOn)) return threshold;
    const uint32_t limit = threshold >> 23 & 0x7F;
    const bool crossed = threshold & kThermBelowWanted ? kTemperature < limit : kTemperature > limit;
    return threshold | kThermDone | (crossed ? kThermAbove : 0);
}

uint32_t GuestImpl::mfspr(uint32_t number) {
    number &= 1023;
    if (number >= kUmmcr0 && number <= kUpmc4) number += kMmcr0 - kUmmcr0;
    switch (number) {
        case kDec: return decrementer();
        case kTblWrite: return uint32_t(timebase());
        case kTbuWrite: return uint32_t(timebase() >> 32);
        case kThrm1: case kThrm2: return thermometer(spr_[number]);
        default: break;
    }
    if (!kept(number) && registers_.first(number))
        DOL_BRIDGE_LOG(NUE_LOG_WARN, "the program reads the special register %u, which nobody answers: %08x", number, spr_[number]);
    return spr_[number];
}

void GuestImpl::mtspr(uint32_t number, uint32_t value) {
    number &= 1023;
    switch (number) {
        case kDec: return set_decrementer(value);
        case kTblWrite: return set_timebase(((clock_->now() + timebase_offset_) & 0xFFFFFFFF00000000) | value);
        case kTbuWrite: return set_timebase(uint64_t(value) << 32 | uint32_t(clock_->now() + timebase_offset_));
        case kPvr: return;                                  // the version of the processor cannot be written
        case kHid0: value &= ~kHid0Flashes; break;
        case kHid1: value &= 0xF8000000; break;             // the clock's configuration, read only on the console
        case kL2cr: value &= ~1u; break;                    // L2IP: an invalidation is never still going on
        case kThrm1: case kThrm2: value &= ~(kThermAbove | kThermDone); break;
        case kWpar:
            // Bit 31 (BNE) says that bytes wait. It stays 0: whole blocks are gone at once, and the SDK waits for it where only the rest of its own padding is left.
            // Writing the register resets the pipe, which drops that rest.
            pipe_.count = 0;
            value &= ~31u;
            if (value != 0x0C008000 && registers_.first(number))
                DOL_BRIDGE_LOG(NUE_LOG_WARN, "the program moves the write-gather pipe to %08x: it stays where it is", value);
            break;
        case kDmal:
            copy_locked_cache(value);
            value &= ~2u;                                   // DMA_T: the copy is done
            break;
        default:
            if (!kept(number) && registers_.first(number)) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the program writes %08x to the special register %u, which does nothing", value, number);
    }
    spr_[number] = value;
}

}  // namespace nue::legacy::dol::bridge
