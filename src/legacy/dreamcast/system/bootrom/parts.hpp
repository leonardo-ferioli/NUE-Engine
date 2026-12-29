// What the host functions work on.
#pragma once

#include "disc_services.hpp"
#include "nue_legacy/dreamcast/system/bootrom.hpp"
#include "rom_words.hpp"
#include "work_area.hpp"

#include <cstdint>
#include <functional>
#include <set>
#include <utility>

namespace nue::legacy::dreamcast::system {

struct BootRom::Parts {
    Parts(GdDrive& d, Flash& f, BootRomSettings s) : drive(d), flash(f), settings(std::move(s)), disc(d.unit().bus(), d.unit(), settings) {}

    GdDrive& drive;
    Flash& flash;
    const BootRomSettings settings;
    bootrom::DiscServices disc;
    bootrom::RomWords rom;
    Machine* machine = nullptr;
    std::function<void(BootRomExit)> on_exit;
    uint32_t handlers[8] = {};                                     // of the seven groups that a program can add
    bool font_locked = false;
    unsigned unknown = 0;
    std::set<uint64_t> complained;                                 // group and number of the functions that the log has already

    uint8_t* low() const { return machine->base() + kRam; }        // the work area
    int32_t unknown_call(const Context& ctx, const char* group, uint32_t number);               // -1
};

namespace bootrom {

using sh::Jump;

// Each reads the program's registers itself: where the number of the function is differs from one vector to the next.
int32_t system_information(Context& ctx);
int32_t font_service(Context& ctx);
int32_t flash_service(Context& ctx);
Jump disc_service(Context& ctx);
Jump system_service(Context& ctx);

inline BootRom::Parts& parts(Context& ctx) { return sh::service<BootRom>(ctx, kBootRom).parts(); }
template <class T> inline T get(Context& ctx, uint32_t address) { return sh::load<Memory, T>(ctx, parts(ctx).machine->base(), address); }
template <class T> inline void set(Context& ctx, uint32_t address, T value) { sh::store<Memory, T>(ctx, parts(ctx).machine->base(), address, value); }
inline Jump back(Context& ctx, int32_t result) {
    ctx.r[0] = uint32_t(result);
    ctx.pc = ctx.pr;
    return {};
}

}  // namespace bootrom

}  // namespace nue::legacy::dreamcast::system
