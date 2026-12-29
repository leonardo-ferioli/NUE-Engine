// The vectors at 0x8C0000BC and 0x8C0000C0: r6 is the group, r7 the function. Group 0 is the disc, -1 sets things up, and 1 to 7 are the program's own.
#include "parts.hpp"

namespace nue::legacy::dreamcast::system::bootrom {

namespace {

void call(Context& ctx, const GuestCall& c) { if (c.function) sh::call_guest<Env>(ctx, parts(ctx).machine->base(), c.function, c.argument); }

int32_t disc(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    DiscServices& services = p.disc;
    const uint32_t a = ctx.r[4], b = ctx.r[5], function = ctx.r[7];
    ctx.cycles += p.settings.cycles_a_call;
    uint32_t words[4] = {};
    switch (function) {
        case 0:
            for (unsigned i = 0; b && i < DiscServices::parameters_of(a); ++i) words[i] = get<uint32_t>(ctx, b + 4 * i);
            return services.send(a, words);
        case 1: {
            const int32_t answer = services.check(int32_t(a), words);
            for (unsigned i = 0; b && i < 4; ++i) set(ctx, b + 4 * i, words[i]);
            return answer;
        }
        case 2:
            if (const GuestCall c = services.serve(); c.function) {
                call(ctx, c);
                services.called();
            }
            return 0;
        case 3: case 9:
            services.init();
            return 0;
        case 4: {
            const int32_t answer = services.drive_status(words);
            for (unsigned i = 0; a && i < 2; ++i) set(ctx, a + 4 * i, words[i]);
            return answer;
        }
        case 5:
            call(ctx, services.dma_ended(a, b));
            return 0;
        case 6: case 12: return services.transfer(int32_t(a), get<uint32_t>(ctx, b), get<uint32_t>(ctx, b + 4), function == 6);
        case 7: case 13: {
            const int32_t answer = services.check_transfer(int32_t(a), words, function == 7);
            if (b) set(ctx, b, words[0]);
            return answer;
        }
        case 8: return services.abort(int32_t(a));
        case 10: {
            for (unsigned i = 0; i < 4; ++i) words[i] = get<uint32_t>(ctx, a + 4 * i);
            const int32_t answer = services.sector_mode(words);
            for (unsigned i = 1; words[0] == 1 && i < 4; ++i) set(ctx, a + 4 * i, words[i]);
            return answer;
        }
        case 11:
            services.pio_callback(a, b);
            return 0;
        default: return p.unknown_call(ctx, "disc", function);
    }
}

int32_t misc(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    switch (ctx.r[7]) {
        case 0:
            write_vectors(p.low());
            return 0;
        case 1: {                                                  // a function of the program's own for a group. 0 takes it away
            const uint32_t group = ctx.r[4], function = ctx.r[5];
            if (group < 1 || group > 7 || (function && p.handlers[group])) return -1;
            p.handlers[group] = function;
            return 0;
        }
        default: return p.unknown_call(ctx, "misc", ctx.r[7]);
    }
}

}  // namespace

Jump disc_service(Context& ctx) {
    const uint32_t group = ctx.r[6];
    if (group == 0) return back(ctx, disc(ctx));
    if (group == 0xFFFFFFFFu) return back(ctx, misc(ctx));
    BootRom::Parts& p = parts(ctx);
    if (group < 8 && p.handlers[group]) {
        ctx.pc = p.handlers[group];                                // with the registers as they are; it returns to the caller
        return {};
    }
    return back(ctx, p.unknown_call(ctx, "disc and misc: group and", group << 16 | (ctx.r[7] & 0xFFFF)));
}

}  // namespace nue::legacy::dreamcast::system::bootrom
