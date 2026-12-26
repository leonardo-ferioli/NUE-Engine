// The processor's contexts: arrays that the title and the processor share. The title fills one, the processor reports its progress in it.
//
// The XMA context is the Xbox 360's, word for word, but little-endian. The others are known from what titles write in them; unknown bits are left alone.
#pragma once
#include "nue_legacy/xone/com.hpp"

namespace nue::legacy::xone::audio::acp {

inline constexpr uint32_t kSamples = 128, kRate = 48000;    // of one run of a flowgraph

struct Field {
    uint32_t word, shift, bits;
    constexpr uint32_t mask() const { return ((bits < 32 ? 1u << bits : 0) - 1) << shift; }
    constexpr uint32_t of(const uint32_t* w) const { return (w[word] & mask()) >> shift; }
};

// Takes samples from the XMA context with the same number at any speed. Two channels at most.
struct SrcContext { uint32_t word[8]; };
inline constexpr Field kSrcRatio{1, 0, 21}, kSrcRatioNow{4, 0, 21};             // 18 bits after the point: samples of the sound per sample of the result
inline constexpr uint32_t kSrcOne = 1u << 18;

// Writes one channel to a ring of blocks of 128 samples (f32) in the title's memory.
struct DmaContext { uint32_t word[4]; };
inline constexpr Field kDmaRead{1, 0, 5}, kDmaWrite{1, 8, 5}, kDmaFull{1, 16, 1}, kDmaLastBlock{3, 0, 5};
inline constexpr uint32_t kDmaAddress = 2, kDmaAddressMask = ~511u;

struct XmaContext { uint32_t word[16]; };
inline constexpr Field kXmaPackets[2] = {{0, 0, 12}, {1, 0, 12}}, kXmaValid[2] = {{0, 20, 1}, {0, 21, 1}}, kXmaLoopCount{0, 12, 8}, kXmaRingBlocks{0, 22, 5}, kXmaRingWrite{0, 27, 5},
    kXmaSubframe{1, 24, 3}, kXmaRate{1, 27, 2}, kXmaStereo{1, 29, 1}, kXmaRingValid{1, 31, 1}, kXmaOffset{2, 0, 26}, kXmaMetadata{4, 26, 5}, kXmaCurrent{4, 31, 1}, kXmaRingRead{9, 0, 5};
inline constexpr uint32_t kXmaInput[2] = {5, 6}, kXmaRing = 7;

// What the title asks AcpHalAllocateShapeContexts for, and gets. Three kinds are not known from any title yet: they get memory, and nothing uses it.
enum Kind : uint32_t { kSrc, kUnknown1, kUnknown2, kDma, kXma, kUnknown5, kKinds };
struct Allocation { uint32_t count[kKinds]; void* array[kKinds]; uint64_t more[3]; };
static_assert(sizeof(Allocation) == 0x60 && sizeof(SrcContext) == 0x20 && sizeof(DmaContext) == 0x10 && sizeof(XmaContext) == 0x40);

HResult allocate_contexts(Allocation& a);
void release_contexts();
SrcContext* src(uint32_t i);                                // nullptr: there is no such context
DmaContext* dma(uint32_t i);
XmaContext* xma(uint32_t i);

inline uint32_t load(const uint32_t& word) { return std::atomic_ref<uint32_t>(const_cast<uint32_t&>(word)).load(std::memory_order_acquire); }
inline void store(uint32_t& word, uint32_t value) { std::atomic_ref<uint32_t>(word).store(value, std::memory_order_release); }
void change(uint32_t& word, uint32_t mask, uint32_t value);  // only those bits, whatever the title does to the rest

}  // namespace nue::legacy::xone::audio::acp
