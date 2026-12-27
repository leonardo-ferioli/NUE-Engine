#include "nue_legacy/sh/interp/fall_back.hpp"

namespace nue::legacy::sh::interp {
namespace {

// Where the calls that interpreted code has made come back to, the last one at the end. As the host frames of generated code they are only a guess of what the program will do: one that is forgotten, because there are too
// many or because the program left them, costs a turn through the run loop.
class Returns {
public:
    // `mask`: the address bits that tell places in the code apart. A program may come back through another view of the memory.
    explicit Returns(uint32_t mask) : mask_(mask) {}
    void push(uint32_t address) { list_[last_++ % kMost] = address; if (held_ < kMost) ++held_; }
    // The program has come to `address`: true when one of the calls waits for it, which is over then, with all that were made inside of it.
    bool take(uint32_t address) {
        for (unsigned k = 1; k <= held_; ++k) {
            if ((list_[(last_ - k) % kMost] ^ address) & mask_) continue;
            last_ -= k;
            held_ -= k;
            return true;
        }
        return false;
    }
private:
    static constexpr unsigned kMost = 64;                        // a power of two: last_ may wrap around
    const uint32_t mask_;
    uint32_t list_[kMost] = {};
    unsigned last_ = 0, held_ = 0;
};

}  // namespace

void fall_back(const Interpreter& interpreter, const FunctionTable& table, Context& ctx, uint8_t* base, uint32_t until) {
    Returns returns(table.mask());
    const auto stopped = [&] { return ctx.pc == kParked || ctx.pc == until; };
    // Somebody else had the processor, a function or the host. True: it came back to interpreted code.
    const auto ours = [&] { return !stopped() && returns.take(ctx.pc); };
    for (;;) {
        if (ctx.cycles >= ctx.yield_at) {
            const uint32_t at = ctx.pc;
            leave_guest(ctx);
            ctx.host->checkpoint(ctx, base);
            enter_guest(ctx);
            if (ctx.pc != at && !ours()) return;
        }
        const Went went = interpreter.advance(ctx, base);
        if (stopped()) return;
        switch (went.where) {
            case Went::away:
                if (!returns.take(ctx.pc)) return;
                break;
            case Went::call:
                returns.push(went.back);
                if (table.enter(ctx, base) && !ours()) return;
                break;
            case Went::jump:
                if (returns.take(ctx.pc)) break;                 // a return that the program wrote by hand
                [[fallthrough]];
            case Went::branch:
                if (!table.find(ctx.pc) && table.containing(ctx.pc)) return;         // into the middle of a function: whoever waits for this label has it, or the run loop enters it
                [[fallthrough]];
            case Went::on:
                if (Function* f = table.find(ctx.pc)) {
                    f(ctx, base);
                    if (!ours()) return;
                }
                break;
        }
    }
}

}  // namespace nue::legacy::sh::interp
