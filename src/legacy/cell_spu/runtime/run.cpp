// run(): the program counter says where to go on, and what lies there says with what.
//
//   an image covers pc and has a function there      call it. It returns when control leaves it, and it all begins again
//   an image covers pc and has no function there     interpret until it has one
//   no image covers pc                               interpret this code, and look again when the program leaves it, when something was written, or when an image was registered
#include "nue_legacy/cell_spu/ops/control.h"
#include "runtime/pieces.hpp"
#include "runtime/runner.hpp"
#include "runtime/trace.hpp"

#include <atomic>
#include <cstddef>
#include <utility>

namespace nue::legacy::cell_spu {
namespace {
constexpr uint64_t kSteps = 4096;               // interpreted before run() looks round: another thread may have set ctx.leave, or registered an image
constexpr uint64_t kLookAgain = 4096;           // ... of one piece of code before the registry is asked about it again, when something was written, though not to its instructions
constexpr size_t kRecent = 8, kUnknown = 64;

std::atomic<bool> interpreter_only{false};
}  // namespace

SPULeave Runner::run() {
    const FloatMode mode;
    ctx_.image = nullptr;                       // from here on every write counts, also one that comes while the images are compared
    ctx_.base = 0;
    while (stay()) {
        look_round();
        spu_take_interrupt(ctx_);
        const uint32_t pc = ctx_.pc &= kCodeMask;
        if (interpreter_only.load(std::memory_order_relaxed)) [[unlikely]] {
            if (bound_) unbind();
            interpret(ctx_, kSteps);
            continue;
        }
        if (translated(pc)) {
            if (SPUFunc* const function = bound_.function(pc)) {
                function(ctx_, ctx_.ls);
                continue;
            }
        }
        interpret_at(pc);
    }
    return SPULeave(__atomic_load_n(&ctx_.leave, __ATOMIC_ACQUIRE));
}

bool Runner::stay() {
    uint32_t leave = __atomic_load_n(&ctx_.leave, __ATOMIC_ACQUIRE);
    if (leave == kStay) [[likely]] return true;
    // The host may end the program from another thread at any time, and that word must not be written over.
    if (leave != kReload || !__atomic_compare_exchange_n(&ctx_.leave, &leave, uint32_t(kStay), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return false;
    ++epoch_;
    return true;
}

void Runner::look_round() {
    const uint32_t changed = __atomic_load_n(&ctx_.image_changed, __ATOMIC_ACQUIRE), images = registry().count();
    if (changed != changed_) changed_ = changed, ++epoch_;
    if (images != images_) images_ = images, unknown_.clear(), ++epoch_;                        // one of them may be what was unknown
}

bool Runner::translated(uint32_t pc) {
    if (bound_.covers(pc)) {
        if (bound_epoch_ == epoch_) [[likely]] return true;
        if (bound_.lies_in(ctx_.ls)) { bound_epoch_ = epoch_; return true; }
    }
    if (bound_) unbind();
    Unknown* const here = unknown_at(pc);
    if (!here || here->epoch != epoch_) {
        for (const Place& place : recent_) {                            // a program that goes to and fro, or that was patched and is itself again
            if (place.covers(pc) && place.lies_in(ctx_.ls)) { bind(place); return true; }
        }
    }
    // The same instructions may belong to another program now, with other data or other functions behind them. Asking costs as much as interpreting for a while, so that comes first.
    if (here && still_there(*here) && (here->asked == epoch_ || here->since < kLookAgain)) return false;
    const Place found = registry().find(ctx_.ls, pc);
    if (found) bind(found);
    else if (here) here->asked = epoch_, here->since = 0;
    return bool(found);
}

void Runner::bind(Place place) {
    bound_ = place;
    bound_epoch_ = epoch_;
    ctx_.base = place.base();
    ctx_.image = &place.image->image();
    std::erase_if(recent_, [&](const Place& p) { return p.image == place.image && p.start == place.start; });
    recent_.insert(recent_.begin(), place);
    if (recent_.size() > kRecent) recent_.pop_back();
    trace_image(place);
}

// What was written next to the image did not count while it was bound (code_written()), so nothing that was known about other places is certain.
void Runner::unbind() {
    ctx_.image = nullptr;
    ctx_.base = 0;
    bound_ = {};
    ++epoch_;
}

Runner::Unknown* Runner::unknown_at(uint32_t pc) {
    for (Unknown& unknown : unknown_) if (unknown.code.extent.covers(pc)) return &unknown;
    return nullptr;
}

bool Runner::still_there(Unknown& unknown) {
    if (unknown.epoch != epoch_ && unknown.code.identity(ctx_.ls) != unknown.identity) return false;
    unknown.epoch = epoch_;
    return true;
}

void Runner::interpret_at(uint32_t pc) {
    Unknown* here = unknown_at(pc);
    if (here && !still_there(*here)) {
        unknown_.erase(unknown_.begin() + (here - unknown_.data()));
        here = nullptr;
    }
    if (!here) {
        if (unknown_.size() == kUnknown) unknown_.erase(unknown_.begin());
        UnknownCode code = unknown_code(ctx_.ls, pc, bound_);
        const uint64_t identity = code.identity(ctx_.ls);
        bool first = false;
        MissedCode& missed = missed_code(ctx_.ls, code.extent, identity, first);
        if (first) trace_missed(ctx_.ls, pc, code.extent, missed.hash, bound_);
        here = &unknown_.emplace_back(Unknown{std::move(code), identity, &missed, epoch_, epoch_});
    }
    const uint64_t done = interpret_piece(ctx_, kSteps, here->code.extent, bound_);
    here->missed->instructions.fetch_add(done, std::memory_order_relaxed);
    here->since += done;
}

SPULeave run(SPUContext& ctx) { return Runner(ctx).run(); }
void set_interpreter_only(bool on) { interpreter_only.store(on, std::memory_order_relaxed); }

}  // namespace nue::legacy::cell_spu
