#include "broadband/shim.hpp"
#include "third_party/libogc/challenge.hpp"

#include <utility>

namespace nue::legacy::gamecube::bba {
namespace {
enum Register : uint32_t { kId = 0x00, kRevision = 0x01, kMask = 0x02, kStatus = 0x03, kDevice = 0x04, kStart = 0x05, kChallenge = 0x08, kResponse = 0x09, kResult = 0x0B, kReset = 0x0F };
constexpr uint32_t kIdentity = 0x04020200;                   // what the expansion interface answers to "who is there"
constexpr uint8_t kRevisionByte = 0xF0;
constexpr uint8_t kGood = 1, kBad = 2;
constexpr uint8_t byte_of(uint32_t value, uint32_t index) { return index < 4 ? uint8_t(value >> (24 - 8 * index)) : uint8_t(0); }
}  // namespace

Shim::Shim(dol::Clock& clock, std::function<void()> changed) : clock_(clock), changed_(std::move(changed)) {}
Shim::~Shim() {
    if (asking_) clock_.cancel(asking_);
}

void Shim::reset() {
    if (asking_) clock_.cancel(asking_);
    asking_ = 0;
    mask_ = status_ = start_ = result_ = 0;
    challenge_ = answer_ = 0;
    proved_ = false;
}

uint8_t Shim::read(uint32_t reg, uint32_t index, bool chip) {
    switch (reg) {
    case kId: return byte_of(kIdentity, index);
    case kRevision: return index ? 0 : kRevisionByte;
    case kMask: return index ? 0 : mask_;
    case kStatus: return index ? 0 : status(chip);
    case kDevice: return byte_of(uint32_t(device_) << 16, index);
    case kStart: return index ? 0 : start_;
    case kChallenge: return byte_of(challenge_, index);
    case kResponse: return byte_of(answer_, index);
    case kResult: return index ? 0 : result_;
    case kReset:                                             // a driver that begins reads it, and throws the byte away
        if (!index) reset();
        return 0;
    default:
        if (seen_.first(reg)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Broadband Adapter: register %02X of the adapter was read, and nobody knows it: 0", unsigned(reg));
        return 0;
    }
}

void Shim::write(uint32_t reg, uint32_t index, uint8_t value) {
    switch (reg) {
    case kMask: if (!index) mask_ = value; return;
    case kStatus: if (!index) status_ &= uint8_t(~value); return;              // the chip's bit is a level: it goes when the chip's own interrupt is acknowledged
    case kDevice:
        if (index == 0) device_ = uint16_t((device_ & 0x00FF) | value << 8);
        if (index == 1) device_ = uint16_t((device_ & 0xFF00) | value);
        return;
    case kStart: if (!index) start(value); return;
    case kResponse:
        if (index < 4) answer_ = (answer_ & ~(0xFFu << (24 - 8 * index))) | uint32_t(value) << (24 - 8 * index);
        if (index == 3) answered();
        return;
    case kReset: if (!index) reset(); return;
    default:
        if (seen_.first(0x100 | reg)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Broadband Adapter: register %02X of the adapter was written (%02X), and nobody knows it", unsigned(reg), unsigned(value));
        return;
    }
}

// Once after a reset, a moment after the driver has said that it is there.
void Shim::start(uint8_t value) {
    start_ = value;
    if (proved_ || asking_ || !value) return;
    asking_ = clock_.after(clock_.microseconds(1000), [this] {
        asking_ = 0;
        proved_ = true;
        mixed_ = (mixed_ ^ uint32_t(clock_.now())) * 0x9E3779B1u + 0x7F4A7C15u;
        challenge_ = mixed_;
        status_ |= kAsked;
        changed_();
    });
}

// What the console's adapter does with a driver that answers wrong is not known. This one says so and goes on: a wrong answer is NUE's mistake sooner than the game's.
void Shim::answered() {
    if (!proved_) return;                                    // nobody asked
    result_ = answer_ == challenge_answer(challenge_, kRevisionByte, device_) ? kGood : kBad;
    if (result_ == kBad && seen_.first(0x200)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Broadband Adapter: the driver answered the challenge %08X with %08X, which is wrong. The adapter goes on", unsigned(challenge_), unsigned(answer_));
    status_ |= kFinished;
}

}  // namespace nue::legacy::gamecube::bba
