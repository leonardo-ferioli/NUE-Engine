#include "runtime/pieces.hpp"
#include "interp/interpreter.hpp"
#include "runtime/word.hpp"

#include <vector>

namespace nue::legacy::cell_spu {
namespace {
// Each decoded word by its address, with the word itself: another word there is decoded again. One table for each thread, as in interp/interpret.cpp.
isa::Insn* decoded_words() {
    thread_local std::vector<isa::Insn> all;
    if (all.empty()) all.assign(kLocalStore / 4, isa::decode(0));
    return all.data();
}
}  // namespace

uint64_t interpret_piece(SPUContext& ctx, uint64_t steps, const Extent& extent, const Place& known) {
    isa::Insn* const decoded = decoded_words();
    const uint32_t changed = ctx.image_changed;
    uint64_t done = 0;
    do {
        const uint32_t pc = ctx.pc & kCodeMask, word = word_at(ctx.ls, pc);
        if (decoded[pc / 4].word != word) [[unlikely]] decoded[pc / 4] = isa::decode(word);
        const isa::Insn n = decoded[pc / 4];                            // a copy: the host may run another program in this thread before the instruction is over
        ctx.pc = (pc + 4) & kCodeMask;
        if (!interp::compute(ctx, n)) interp::control(ctx, n, pc);
        ++done;
    } while (done < steps && !ctx.leave && ctx.image_changed == changed && extent.covers(ctx.pc) && !known.function(ctx.pc));
    return done;
}

}  // namespace nue::legacy::cell_spu
