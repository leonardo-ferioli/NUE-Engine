// The way of one instruction: read, decoded, paid, run. The groups are in files of their own (processor.hpp).
#include "interp/processor.hpp"

#include "emit/flow_cost.hpp"

#include <memory>

namespace nue::legacy::sh::interp {
namespace {

// Every word, decoded: 12 bytes each, 768 KiB for a processor, made when its first instruction runs.
struct Words {
    std::unique_ptr<Instruction[]> of = std::make_unique<Instruction[]>(65536);
    explicit Words(Profile profile) { for (uint32_t w = 0; w < 65536; ++w) of[w] = isa::decode(0, uint16_t(w), profile); }
};
const Instruction* words(Profile profile) {
    if (profile == Profile::sh4) {
        static const Words sh4(Profile::sh4);
        return sh4.of.get();
    }
    static const Words sh2(Profile::sh2);
    return sh2.of.get();
}

}  // namespace

Instruction Processor::fetch(uint32_t address) const {
    if (address & 1) fatal("sh: the program goes to %08X, an odd address (pr %08X)", unsigned(address), unsigned(ctx.pr));
    Instruction i = words(profile)[load(address, 2) & 0xFFFF];
    i.address = address;
    return i;
}

void Processor::execute(const Instruction& i, uint32_t pc) const {
    if (i.is(isa::kFpu) ? run_fpu(*this, i) : (run_integer(*this, i) || run_memory(*this, i, pc) || run_system(*this, i))) return;
    fatal("sh: nobody interprets %s, at %08X", isa::row(i.op).name, unsigned(i.address));
}

Went Interpreter::advance(Context& ctx, uint8_t* base) const {
    const Processor p{ctx, base, profile_, access_};
    const Instruction i = p.fetch(ctx.pc);
    if (!i.valid()) fatal("sh: %04X at %08X is not an instruction of this processor (%s, pr %08X)", unsigned(i.word), unsigned(i.address), profile_name(profile_), unsigned(ctx.pr));
    ctx.cycles += recomp::cost_of(i.op);
    if (i.is(isa::kBranch)) return run_jump(p, i);
    if (i.op == Op::trapa || i.op == Op::sleep) return run_stop(p, i);
    const uint32_t next = i.address + 2;
    p.execute(i, i.address);
    ctx.pc = next;
    if (i.op != Op::ldc_sr && i.op != Op::ldc_l_sr) return {};
    // It may have let an interrupt in that was waiting.
    p.outside([&](Host& host) { host.checkpoint(ctx, base); });
    return ctx.pc == next ? Went{} : Went{Went::away, 0};
}

void Interpreter::run(Context& ctx, uint8_t* base, uint32_t until, bool (*leave)(void*, uint32_t), void* user) const {
    const auto over = [&] { return ctx.pc == until || ctx.pc == kParked || (leave && leave(user, ctx.pc)); };
    while (!over()) {
        if (ctx.cycles >= ctx.yield_at) {
            leave_guest(ctx);
            ctx.host->checkpoint(ctx, base);
            enter_guest(ctx);
            if (over()) return;
        }
        advance(ctx, base);                                      // also when the host still wants to be asked: the program has to go on
    }
}

}  // namespace nue::legacy::sh::interp
