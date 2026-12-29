// Puts the services into a machine.
#include "nue_legacy/dreamcast/system/bootrom.hpp"

#include "nue/core.h"
#include "parts.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dreamcast::system {

using namespace bootrom;

int32_t BootRom::Parts::unknown_call(const Context& ctx, const char* group, uint32_t number) {
    ++unknown;
    uint64_t key = number;
    for (const char* c = group; *c; ++c) key += uint64_t(uint8_t(*c)) << 48;                    // the names of the groups have different sums
    if (complained.insert(key).second)
        nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "boot ROM: %s function %X is not known (called from %08X with r4 %08X, r5 %08X): the answer is -1", group, unsigned(number), unsigned(ctx.pr), unsigned(ctx.r[4]), unsigned(ctx.r[5]));
    return -1;
}

BootRom::BootRom(GdDrive& drive, Flash& flash, BootRomSettings settings) : parts_(std::make_unique<Parts>(drive, flash, std::move(settings))) {}
BootRom::~BootRom() {
    if (!parts_->machine) return;
    parts_->machine->devices().remove(parts_->rom);
    parts_->machine->set_service(kBootRom, nullptr);
}

void BootRom::set_font(std::span<const uint8_t> font) { parts_->rom.set_font(font); }
void BootRom::on_exit(std::function<void(BootRomExit)> action) { parts_->on_exit = std::move(action); }
unsigned BootRom::unknown_calls() const { return parts_->unknown + parts_->disc.unknown(); }

void BootRom::install(Machine& machine) {
    Parts& p = *parts_;
    if (p.machine != &machine) {
        if (p.machine) p.machine->devices().remove(p.rom);
        p.machine = &machine;
        machine.devices().add(0x00000000, RomWords::kBytes, p.rom, "boot ROM");
    }
    machine.set_service(kBootRom, this);
    const struct { uint32_t address; sh::Function* function; } calls[] = {
        {kSystemInformation, &sh::guest_function<Env, &system_information>}, {kFontService, &sh::guest_function<Env, &font_service>}, {kFlashService, &sh::guest_function<Env, &flash_service>},
        {kDiscService, &sh::guest_function<Env, &disc_service>}, {kDiscServiceInside, &sh::guest_function<Env, &disc_service>}, {kSystemService, &sh::guest_function<Env, &system_service>},
    };
    for (const auto& c : calls) machine.functions().set(c.address, c.function);
    p.disc.write_inside = [&machine](uint32_t address, const uint8_t* bytes, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i) sh::store<Memory, uint8_t>(machine.context(), machine.base(), address + i, bytes[i]);
    };
    p.disc.init();
    std::fill(std::begin(p.handlers), std::end(p.handlers), 0u);
    p.font_locked = false;
    write_work_area(p.low(), p.flash);
}

}  // namespace nue::legacy::dreamcast::system
