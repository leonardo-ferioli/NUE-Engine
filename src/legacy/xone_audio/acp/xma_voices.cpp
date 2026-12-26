#include "acp/xma_voices.hpp"

#include "apu/heap.hpp"
#include "nue_legacy/x360/xma_unit.hpp"

#include "nue/core.h"

#include <bit>

namespace nue::legacy::xone::audio::acp {
namespace {
constexpr uint32_t kWords = 16, kRingBlock = 256;           // bytes: 128 samples of 16 bits of one channel
inline uint32_t big(uint32_t v) { return std::endian::native == std::endian::little ? __builtin_bswap32(v) : v; }
}  // namespace

struct XmaVoices::Group {
    std::unique_ptr<x360::XmaUnit> unit;
    uint32_t* shadow = nullptr;                             // 32 contexts, big-endian
    uint32_t channels[kGroup] = {};
    uint32_t get(uint32_t slot, uint32_t word) const { return big(load(shadow[slot * kWords + word])); }
    void set(uint32_t slot, uint32_t word, uint32_t value) { store(shadow[slot * kWords + word], big(value)); }
    void set(uint32_t slot, Field f, uint32_t value) { set(slot, f.word, (get(slot, f.word) & ~f.mask()) | ((value << f.shift) & f.mask())); }
    uint32_t get(uint32_t slot, Field f) const { return (get(slot, f.word) & f.mask()) >> f.shift; }
};

XmaVoices::XmaVoices() : groups_(apu::kPrivate / (kGroup * sizeof(XmaContext))) {}
XmaVoices::~XmaVoices() = default;

XmaVoices::Group* XmaVoices::group(uint32_t i, bool make) {
    const uint32_t n = i / kGroup;
    if (n >= groups_.size() || !xma(i)) return nullptr;
    if (!groups_[n] && make && apu::base()) {
        x360::XmaUnit::Desc d;
        d.physical = apu::base();
        d.physical_bytes = apu::block_bytes();
        d.context_array = apu::private_part() + n * uint32_t(kGroup * sizeof(XmaContext));
        d.context_count = kGroup;
        auto g = std::make_unique<Group>();
        g->shadow = reinterpret_cast<uint32_t*>(d.physical + d.context_array);
        if ((g->unit = x360::XmaUnit::create(d))) groups_[n] = std::move(g);
    }
    return groups_[n].get();
}

bool XmaVoices::start(uint32_t i) {
    Group* g = group(i, true);
    if (!g) return false;
    const uint32_t slot = i % kGroup;
    const XmaContext& c = *xma(i);
    g->unit->clear(0, 1u << slot);                          // the decoder forgets the last sound
    for (uint32_t w = 0; w < kWords; ++w) g->set(slot, w, load(c.word[w]));
    // Titles start an empty context to clear it, and fill it without waiting: nothing may be written back to it now.
    if (!g->get(slot, kXmaValid[0]) && !g->get(slot, kXmaValid[1]) && !g->get(slot, kXmaRing)) { g->channels[slot] = 0; return false; }
    g->channels[slot] = g->get(slot, kXmaStereo) + 1;
    // The unit takes addresses as they come: only those of the title's memory are for it.
    for (const uint32_t b : {0u, 1u}) if (g->get(slot, kXmaValid[b]) && !apu::from_apu(g->get(slot, kXmaInput[b]), uint64_t(g->get(slot, kXmaPackets[b])) * 2048)) g->set(slot, kXmaValid[b], 0);
    if (!apu::from_apu(g->get(slot, kXmaRing), uint64_t(g->get(slot, kXmaRingBlocks)) * kRingBlock)) {
        NUE_LOGW("xone", "audio processor: XMA context %u has no memory for its samples", i);
        g->set(slot, kXmaRingValid, 0);
    }
    decode(*g, i);
    return true;
}

bool XmaVoices::input(uint32_t i, uint32_t which) {
    Group* g = group(i, false);
    if (!g || which > 1 || !g->channels[i % kGroup]) return false;
    const uint32_t slot = i % kGroup;
    XmaContext& c = *xma(i);
    const uint32_t packets = kXmaPackets[which].of(c.word), address = load(c.word[kXmaInput[which]]);
    if (!packets || !apu::from_apu(address, uint64_t(packets) * 2048)) return false;
    // With both buffers empty the sound goes on in this one, wherever the unit expected it.
    if (!g->get(slot, kXmaValid[0]) && !g->get(slot, kXmaValid[1])) g->set(slot, kXmaCurrent, which);
    g->set(slot, kXmaInput[which], address);
    g->set(slot, kXmaPackets[which], packets);
    g->set(slot, kXmaValid[which], 1);
    change(c.word[0], kXmaValid[which].mask(), kXmaValid[which].mask());
    decode(*g, i);
    return true;
}

uint32_t XmaVoices::channels(uint32_t i) const {
    const uint32_t n = i / kGroup;
    return n < groups_.size() && groups_[n] ? groups_[n]->channels[i % kGroup] : 0;
}

// Until the ring is full or the input ends; then the title sees where the sound is. The bits of the input buffers go last: with one clear, it fills that buffer.
void XmaVoices::decode(Group& g, uint32_t i) {
    const uint32_t slot = i % kGroup, bit = 1u << slot;
    g.unit->kick(0, bit);
    while (g.unit->work()) {}
    g.unit->lock(0, bit);
    XmaContext& c = *xma(i);
    const auto show = [&](uint32_t word, uint32_t mask) { change(c.word[word], mask, g.get(slot, word)); };
    show(1, kXmaSubframe.mask() | kXmaRingValid.mask());
    show(2, kXmaOffset.mask());
    show(4, kXmaMetadata.mask() | kXmaCurrent.mask());
    show(9, kXmaRingRead.mask());
    show(0, kXmaLoopCount.mask() | kXmaRingWrite.mask() | kXmaValid[0].mask() | kXmaValid[1].mask());
}

bool XmaVoices::read(uint32_t i, float* const* out) {
    Group* g = group(i, false);
    const uint32_t slot = i % kGroup, ch = g ? g->channels[slot] : 0;
    if (!ch) return false;
    const uint32_t blocks = g->get(slot, kXmaRingBlocks);
    const uint8_t* ring = apu::from_apu(g->get(slot, kXmaRing), uint64_t(blocks) * kRingBlock);
    if (!ring || blocks < ch) return false;
    const auto held = [&] { const uint32_t w = g->get(slot, kXmaRingWrite), r = g->get(slot, kXmaRingRead); return g->get(slot, kXmaRingValid) ? (w + blocks - r) % blocks : blocks; };
    if (held() < ch) { decode(*g, i); if (held() < ch) return false; }
    uint32_t at = g->get(slot, kXmaRingRead);
    float samples[2 * kSamples];
    for (uint32_t b = 0; b < ch; ++b, at = at + 1 == blocks ? 0 : at + 1) {                                 // the two channels alternate, across blocks
        uint16_t raw[kSamples];
        std::memcpy(raw, ring + at * kRingBlock, sizeof raw);
        for (uint32_t s = 0; s < kSamples; ++s) samples[b * kSamples + s] = float(int16_t(std::endian::native == std::endian::little ? __builtin_bswap16(raw[s]) : raw[s])) * (1.0f / 32768.0f);
    }
    for (uint32_t s = 0; s < kSamples; ++s) for (uint32_t k = 0; k < ch; ++k) out[k][s] = samples[s * ch + k];
    g->set(slot, kXmaRingRead, at);
    g->set(slot, kXmaRingValid, 1);
    if (held() * 2 < blocks) decode(*g, i);
    return true;
}

}  // namespace nue::legacy::xone::audio::acp
