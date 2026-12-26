#include "acp/flowgraph.hpp"

#include "apu/heap.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::xone::audio::acp {

void Shape::start_xma(uint32_t i) {
    if (!voices_.start(i)) { if (i < sources_.size()) sources_[i].reset(); return; }                       // cleared: nothing of the last sound is left
    if (sources_.size() <= i) sources_.resize(i + 1);
    if (!sources_[i]) sources_[i] = std::make_unique<Resampler>();
    sources_[i]->reset(voices_.channels(i));
}

void Shape::advance_dma(uint32_t i, uint32_t blocks) {
    DmaContext* c = dma(i);
    if (!c) return;
    const uint32_t n = kDmaLastBlock.of(c->word) + 1, read = kDmaRead.of(c->word), write = kDmaWrite.of(c->word), held = kDmaFull.of(c->word) ? n : (write + n - read) % n;
    const uint32_t taken = std::min(blocks, held);
    if (taken) change(c->word[1], kDmaRead.mask() | kDmaFull.mask(), (read + taken) % n);
}

Shape::Buffer* Shape::buffer(uint32_t number, bool make) {
    if (index_[number]) return buffers_[index_[number] - 1].get();
    if (!make) return nullptr;
    if (used_ == buffers_.size()) buffers_.push_back(std::make_unique<Buffer>());
    index_[number] = uint16_t(++used_);
    named_.push_back(uint16_t(number));
    Buffer* b = buffers_[used_ - 1].get();
    std::memset(b->s, 0, sizeof b->s);
    return b;
}

void Shape::resample(uint32_t context, uint32_t left, uint32_t right) {
    const SrcContext* c = src(context);
    Resampler* r = context < sources_.size() ? sources_[context].get() : nullptr;
    Buffer* to[2] = {buffer(left, true), buffer(right, true)};
    if (!c || !r) { messages_.post(Message::blocked_src(context)); return; }
    struct Source { XmaVoices& voices; uint32_t i; } source{voices_, context};
    float sound[2][kSamples];
    float* const out[2] = {sound[0], sound[1]};
    const uint32_t ratio = std::min(kSrcRatio.of(c->word), 4 * kSrcOne);
    if (!r->run(ratio, [](void* user, float* const* p) { auto& s = *static_cast<Source*>(user); return s.voices.read(s.i, p); }, &source, out)) messages_.post(Message::blocked_src(context));
    for (uint32_t k = 0; k < r->channels(); ++k) for (uint32_t s = 0; s < kSamples; ++s) to[k]->s[s] += sound[k][s];
}

void Shape::write_dma(uint32_t context, uint32_t from) {
    DmaContext* c = dma(context);
    const Buffer* b = buffer(from, false);
    if (!c || !b) return;
    const uint32_t n = kDmaLastBlock.of(c->word) + 1, write = kDmaWrite.of(c->word) % n;
    uint8_t* ring = apu::from_apu(load(c->word[kDmaAddress]) & kDmaAddressMask, uint64_t(n) * sizeof b->s);
    if (!ring || kDmaFull.of(c->word)) { messages_.post(Message::blocked_dma(context)); return; }
    std::memcpy(ring + write * sizeof b->s, b->s, sizeof b->s);
    const uint32_t next = (write + 1) % n;
    change(c->word[1], kDmaWrite.mask() | kDmaFull.mask(), next << kDmaWrite.shift | (next == kDmaRead.of(c->word) ? kDmaFull.mask() : 0));        // after the samples
}

void Shape::run(uint32_t address, uint32_t commands) {
    const uint8_t* list = apu::from_apu(address, uint64_t(commands) * 8);
    if (!list && commands) { messages_.post(Message::terminated(0, 1)); return; }
    for (uint32_t i = 0; i < commands; ++i) {
        uint64_t v;
        std::memcpy(&v, list + i * 8, 8);
        const uint32_t kind = v & 31;
        const auto bits = [&](uint32_t from, uint32_t count) { return uint32_t(v >> from) & ((1u << count) - 1); };
        if (kind == 1) buffer(bits(33, 13), true);
        else if (kind == 2) resample(bits(13, 12), bits(25, 13), bits(38, 13));
        else if (kind == 16) write_dma(bits(27, 12), bits(14, 13));
        else if (!(odd_ >> kind & 1)) { odd_ |= 1u << kind; NUE_LOGW("xone", "audio processor: command %u of flowgraphs is not known (%016llx)", kind, (unsigned long long)v); }
    }
    for (const uint16_t n : named_) index_[n] = 0;
    named_.clear();
    used_ = 0;
    messages_.post(Message::completed());
}

}  // namespace nue::legacy::xone::audio::acp
