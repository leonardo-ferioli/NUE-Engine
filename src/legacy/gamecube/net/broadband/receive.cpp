// Receiving: frames go into a ring of pages between BP and RHBP. The guest reads them there and moves RRP on; what does not fit waits on the wire.
#include "broadband/chip.hpp"
#include "broadband/filter.hpp"

#include <algorithm>

namespace nue::legacy::gamecube::bba {
namespace {
constexpr size_t kShortest = 60;                             // a shorter frame is filled up by whoever sends it
constexpr size_t with_the_rest(size_t frame) { return 4 + std::max(frame, kShortest) + 4; }      // the descriptor before it, its checksum after it
}  // namespace

uint32_t Chip::next_receive_page(uint32_t p) const { return p == page(kRhbp) ? page(kBp) : (p + 1) & 0xFFF; }

// The page after the last one of a frame may not be the one that the guest reads next: the ring would look empty.
bool Chip::fits(size_t bytes) const {
    uint32_t p = page(kRwp);
    for (size_t left = bytes; left; left -= std::min<size_t>(left, kPage)) if ((p = next_receive_page(p)) == page(kRrp)) return false;
    return true;
}

void Chip::look() {
    if (arrival_ || !(regs_[kNcra] & kSr)) return;
    const auto frame = wire_.waiting();
    if (frame.empty() || (!fits(with_the_rest(frame.size())) && page(kRwp) != page(kRrp))) return;     // full: the guest makes room, and then somebody looks again
    arrival_ = clock_.after(wire_ticks(frame.size(), clock_.rate()), [this] {
        arrival_ = 0;
        arrive();
    });
}

void Chip::arrive() {
    const auto frame = wire_.waiting();
    if (!(regs_[kNcra] & kSr) || frame.empty()) return;
    const bool full = page(kRwp) != page(kRrp) && !fits(with_the_rest(frame.size()));
    if (!full) {
        if (frame.size() >= 14 && accepts(frame.data(), regs_[kNcrb], &regs_[kPar], &regs_[kMar]) && !store(frame)) lose();       // it never will fit: the guest has made its ring too small
        wire_.taken();
    }
    look();
    changed_();
}

bool Chip::store(std::span<const uint8_t> frame) {
    if (!fits(with_the_rest(frame.size()))) return false;
    const uint32_t first = page(kRwp);
    uint32_t p = first, offset = 4;
    const auto put = [&](uint8_t b) {
        memory(p, offset) = b;
        if (++offset < kPage) return;
        offset = 0;
        p = next_receive_page(p);
    };
    static constexpr uint8_t kNothing[kShortest] = {};
    const std::span<const uint8_t> filling(kNothing, kShortest - std::min(frame.size(), kShortest));
    for (const uint8_t b : frame) put(b);
    for (const uint8_t b : filling) put(b);
    const uint32_t crc = crc32(filling, crc32(frame));
    for (uint32_t i = 0; i < 4; ++i) put(uint8_t(crc >> 8 * i));
    if (offset) p = next_receive_page(p);

    // The page of the next frame, the length with the checksum and without these four bytes, and what there is to say about it.
    const uint32_t length = uint32_t(with_the_rest(frame.size()) - 4), status = frame[0] & 1 ? kMf : 0, descriptor = p | length << 12 | status << 24;
    for (uint32_t i = 0; i < 4; ++i) memory(first, i) = uint8_t(descriptor >> 8 * i);
    set(kRwp, p);
    regs_[kLrps] = uint8_t(status);
    count_arrival();
    return true;
}

void Chip::lose() {
    if (get(kMpc) != 0xFFFF) set(kMpc, get(kMpc) + 1u);
    regs_[kIr] |= kRbfi;
}

// One interrupt for one, two, four or eight frames, or for those that came when RXINTT ran out after the last one.
void Chip::count_arrival() {
    static constexpr uint32_t kFrames[] = {1, 2, 4, 8};
    stop(patience_);
    if (++arrived_ >= kFrames[regs_[kNcrb] >> 6]) {
        arrived_ = 0;
        regs_[kIr] |= kRi;
    } else if (const uint64_t units = get(kRxintt)) {        // of 40 ns
        patience_ = clock_.after(units * 40 * clock_.rate() / 1000000000 + 1, [this] {
            patience_ = 0;
            arrived_ = 0;
            regs_[kIr] |= kRi;
            changed_();
        });
    }
}

}  // namespace nue::legacy::gamecube::bba
