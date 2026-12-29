#include "interface/aram.hpp"

#include "common/note.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::dol::audio {
namespace {
constexpr uint32_t kWrap = 64u << 20, kSecondMemory = 0x10000000;
constexpr uint32_t kSize = 0x12, kMode = 0x16, kRefresh = 0x1A, kMainHigh = 0x20, kMainLow = 0x22, kAramHigh = 0x24, kAramLow = 0x26, kCountHigh = 0x28, kCountLow = 0x2A;

void set_high(uint32_t& reg, uint16_t value, uint16_t bits) { reg = (reg & 0xFFFF) | uint32_t(value & bits) << 16; }
void set_low(uint32_t& reg, uint16_t value) { reg = (reg & 0xFFFF0000) | (value & 0xFFE0); }
}  // namespace

AramDma::AramDma(Machine& machine, std::span<uint8_t> ram, std::function<void()> done) : machine_(machine), ram_(ram), done_(std::move(done)) {}
AramDma::~AramDma() { for (const Clock::Event event : events_) machine_.clock.cancel(event); }

bool AramDma::mine(uint32_t offset) { return offset == kSize || offset == kMode || offset == kRefresh || (offset >= kMainHigh && offset <= kCountLow); }

uint16_t AramDma::read(uint32_t offset) const {
    switch (offset) {
        case kSize: return size_;
        case kMode: return 1;                                       // the memory's controller is ready
        case kRefresh: return refresh_;
        case kMainHigh: return uint16_t(main_ >> 16);
        case kMainLow: return uint16_t(main_);
        case kAramHigh: return uint16_t(aram_ >> 16);
        case kAramLow: return uint16_t(aram_);
        case kCountHigh: return uint16_t(count_ >> 16);
        default: return uint16_t(count_);
    }
}

void AramDma::write(uint32_t offset, uint16_t value) {
    switch (offset) {
        case kSize: size_ = value & 0x7F; break;
        case kMode: break;
        case kRefresh: refresh_ = value & 0x7FF; break;
        case kMainHigh: set_high(main_, value, 0x3FF); break;
        case kMainLow: set_low(main_, value); break;
        case kAramHigh: set_high(aram_, value, 0x3FF); break;
        case kAramLow: set_low(aram_, value); break;
        case kCountHigh: set_high(count_, value, 0x83FF); break;
        case kCountLow:
            set_low(count_, value);
            start();
            break;
    }
}

// The bytes move at once and the end is told when it is due: a game must not look before that. One that starts the next transfer without waiting gets both, one after the
// other, with an interrupt for each.
void AramDma::start() {
    const uint32_t bytes = count_ & 0x03FFFFFF;
    copy(main_, aram_, bytes, (count_ & 0x80000000) != 0);
    main_ = (main_ + bytes) & 0x03FFFFFF;
    aram_ = (aram_ + bytes) & 0x03FFFFFF;
    count_ &= 0x80000000;
    // 246 cycles of the processor for 32 bytes, as measured on a console; twelve of them are one tick.
    free_at_ = std::max(free_at_, machine_.clock.now()) + (uint64_t(bytes / 32) * 246 + 11) / 12;
    ++pending_;
    events_.push_back(machine_.clock.at(free_at_, [this] {
        events_.erase(events_.begin());                             // they end in the order in which they began
        --pending_;
        done_();
    }));
}

void AramDma::copy(uint32_t main, uint32_t aram, uint32_t bytes, bool to_main) {
    while (bytes) {
        const uint32_t part = std::min(bytes, kWrap - aram);
        uint8_t* m = machine_.memory.at(main, part);
        if (!m) {
            if (!told_) DOL_AUDIO_LOG(NUE_LOG_WARN, "a transfer to or from audio memory leaves main memory: %u bytes at %08X", unsigned(part), unsigned(main));
            told_ = true;
            return;
        }
        uint8_t* there = nullptr;
        uint32_t real = 0;                                          // how much of the part has memory behind it
        if (!ram_.empty()) {
            if (aram < ram_.size()) { there = ram_.data() + aram; real = std::min(part, uint32_t(ram_.size()) - aram); }
        } else if ((there = machine_.memory.at(kSecondMemory + aram, part))) {
            real = part;
        }
        if (to_main) {
            if (real) std::memmove(m, there, real);
            std::memset(m + real, 0, part - real);
        } else if (real) {
            std::memmove(there, m, real);
        }
        main += part;
        aram = 0;
        bytes -= part;
    }
}

}  // namespace nue::legacy::dol::audio
