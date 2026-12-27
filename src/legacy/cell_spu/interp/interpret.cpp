// interpret(): one instruction after the other from the local store.
//
// A word is decoded once and kept by its address with the word itself. The next time it is only compared, so code that is overwritten, by the program or by a transfer, needs no
// notice: another word is another instruction.
#include "interp/interpreter.hpp"
#include "nue_legacy/cell_spu/ops/host_mode.h"

#include <array>
#include <memory>
#include <vector>

namespace nue::legacy::cell_spu {
namespace {
constexpr uint32_t kWords = kLocalStore / 4;

// One for each thread that interprets, whatever contexts it runs.
isa::Insn* decoded_words() {
    thread_local std::vector<isa::Insn> all;
    if (all.empty()) all.assign(kWords, isa::decode(0));
    return all.data();
}

// The addresses for which an image has a function, as a bit for each word of the local store.
class Places {
public:
    void look(const SPUImage& image, uint32_t base) {
        if (!image.relocatable) base = 0;
        if (functions_ == image.functions && count_ == image.function_count && hash_ == image.hash && base_ == base) return;
        functions_ = image.functions, count_ = image.function_count, hash_ = image.hash, base_ = base;
        bits_.fill(0);
        for (uint32_t n = 0; n < image.function_count; ++n) {
            const uint32_t at = ((image.functions[n].address + base) & kCodeMask) / 4;
            if (image.functions[n].host) bits_[at / 64] |= 1ull << (at % 64);
        }
    }
    bool has(uint32_t pc) const { return bits_[pc / 256] >> (pc / 4 % 64) & 1; }
private:
    const SPUFuncMapping* functions_ = nullptr;
    uint32_t count_ = 0, base_ = 0;
    uint64_t hash_ = 0;
    std::array<uint64_t, kWords / 64> bits_{};
};

// The caller holds a FloatMode as a rule; one that does not gets the same results.
class HostMode {
public:
    HostMode() : change_(!spu_host_mode_is_set()), before_(change_ ? spu_host_mode_enter() : 0) {}
    ~HostMode() { if (change_) spu_host_mode_leave(before_); }
    HostMode(const HostMode&) = delete;
    HostMode& operator=(const HostMode&) = delete;
private:
    bool change_;
    uint32_t before_;
};

uint32_t word_at(const uint8_t* ls, uint32_t pc) {
    uint32_t w;
    std::memcpy(&w, ls + pc, sizeof w);
    return __builtin_bswap32(w);
}
}  // namespace

SPULeave interpret(SPUContext& ctx, uint64_t steps, const SPUImage* image) {
    thread_local std::unique_ptr<Places> kept;
    const Places* places = nullptr;
    if (image && image->function_count) {
        if (!kept) kept = std::make_unique<Places>();
        kept->look(*image, ctx.base);
        places = kept.get();
    }
    isa::Insn* const decoded = decoded_words();
    const HostMode mode;
    for (; steps && ctx.leave == kStay; --steps) {
        const uint32_t pc = ctx.pc & kCodeMask;
        if (places && places->has(pc)) break;
        isa::Insn& n = decoded[pc / 4];
        if (const uint32_t word = word_at(ctx.ls, pc); n.word != word) [[unlikely]] n = isa::decode(word);
        ctx.pc = (pc + 4) & kCodeMask;
        if (!interp::compute(ctx, n)) interp::control(ctx, n, pc);
    }
    return SPULeave(ctx.leave);
}

}  // namespace nue::legacy::cell_spu
