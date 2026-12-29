// The other vectors: what the console is (0x8C0000B0), the font (B4), the flash memory (B8), and leaving (E0).
#include "parts.hpp"

#include "nue/core.h"

#include <vector>

namespace nue::legacy::dreamcast::system::bootrom {

namespace {

constexpr uint32_t kIconBytes = 704, kBorder = 0x00C0BEBC;         // the grey of the console's first picture

}  // namespace

// ---------------------------------------------------------------------------------------------------- r7
int32_t system_information(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    switch (ctx.r[7]) {
        case 0:
            write_identity(p.low(), p.flash);
            return 0;
        case 2: {                                                  // pictures of the ROM, which nobody may give away: ours are empty
            if (ctx.r[4] > 9) return -1;
            if (p.complained.insert(uint64_t(1) << 40).second) nue_log_write(NUE_LOG_INFO, "dreamcast.system", nullptr, 0, "boot ROM: picture %u of the ROM was asked for: it is blank", unsigned(ctx.r[4]));
            for (uint32_t i = 0; i < kIconBytes; ++i) set(ctx, ctx.r[5] + i, uint8_t(0));
            return int32_t(kIconBytes);
        }
        case 3: return int32_t(kConsoleId);
        default: return p.unknown_call(ctx, "system information", ctx.r[7]);
    }
}

// ---------------------------------------------------------------------------------------------------- r1
int32_t font_service(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    switch (ctx.r[1]) {
        case 0: return int32_t(BootRom::kFont);
        case 1:
            if (p.font_locked) return -1;
            p.font_locked = true;
            return 0;
        case 2:
            p.font_locked = false;
            return 0;
        default: return p.unknown_call(ctx, "font", ctx.r[1]);
    }
}

// ---------------------------------------------------------------------------------------------------- r7
int32_t flash_service(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    const uint32_t a = ctx.r[4], memory = ctx.r[5], count = ctx.r[6];
    switch (ctx.r[7]) {
        case 0: {
            const FlashPartition* partition = Flash::partition(a);
            if (!partition) return -1;
            set(ctx, memory, partition->offset);
            set(ctx, memory + 4, partition->bytes);
            return 0;
        }
        case 1: case 2: {
            if (count > Flash::kBytes) return -1;
            std::vector<uint8_t> bytes(count);
            if (ctx.r[7] == 1) {
                if (!p.flash.fetch(a, bytes.data(), count)) return -1;
                for (uint32_t i = 0; i < count; ++i) set(ctx, memory + i, bytes[i]);
            } else {
                for (uint32_t i = 0; i < count; ++i) bytes[i] = get<uint8_t>(ctx, memory + i);
                if (!p.flash.program(a, bytes.data(), count)) return -1;
            }
            return int32_t(count);
        }
        case 3: return p.flash.erase(a) ? 0 : -1;
        default: return p.unknown_call(ctx, "flash", ctx.r[7]);
    }
}

// ---------------------------------------------------------------------------------------------------- r4
namespace {

int32_t check_disc(BootRom::Parts& p) {
    GdDisc* disc = p.drive.disc();
    if (!disc) return -1;
    // The console reads a part of the disc's description again, and puts it 256 bytes behind its place.
    constexpr uint32_t kTo = kSystemArea + 0x100, kSectors = 7;
    uint8_t sector[2048];
    for (uint32_t i = 0; i < kSectors; ++i) {
        if (!disc->read_data(disc->boot_area() + i, sector)) return -1;
        p.machine->write_block(physical(kTo + 2048 * i), sector, sizeof sector);
    }
    p.machine->wrote_code(physical(kTo), 2048 * kSectors);
    return 0;
}

Jump leave(Context& ctx, BootRomExit where) {
    BootRom::Parts& p = parts(ctx);
    ctx.pc = kSystemService;
    if (p.machine->stopped()) return {};                           // the machine looks here once more before it leaves the program
    static constexpr const char* kWhere[] = {"to start again", "to the console's menu", "to the menu for music"};
    nue_log_write(NUE_LOG_INFO, "dreamcast.system", nullptr, 0, "the program leaves %s (from %08X)", kWhere[unsigned(where)], unsigned(ctx.pr));
    if (p.on_exit) p.on_exit(where);
    if (ctx.pc == kSystemService) p.machine->stop();                         // nobody started another program: this one does not go on
    return {};
}

}  // namespace

Jump system_service(Context& ctx) {
    BootRom::Parts& p = parts(ctx);
    switch (int32_t(ctx.r[4])) {
        case -1: return leave(ctx, BootRomExit::reset);
        case 0:                                                    // the ROM's own way out of its picture
            p.machine->write(0x005F6910, 0, 4);
            p.machine->write(0x005F8040, kBorder, 4);
            return back(ctx, int32_t(kBorder));
        case 1: return leave(ctx, BootRomExit::menu);
        case 2: return back(ctx, check_disc(p));
        case 3: return leave(ctx, BootRomExit::cd_menu);
        default: return back(ctx, p.unknown_call(ctx, "system", ctx.r[4]));
    }
}

}  // namespace nue::legacy::dreamcast::system::bootrom
