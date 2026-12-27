#include "emit/unit.hpp"

#include "emit/flow_constants.hpp"
#include "emit/out_layout.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::mips::recomp {

void Unit::line(const char* format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    const int n = std::vsnprintf(nullptr, 0, format, args);
    va_end(args);
    out_.append(size_t(indent) * 4, ' ');
    if (n > 0) {
        const size_t at = out_.size();
        out_.resize(at + size_t(n) + 1);
        std::vsnprintf(out_.data() + at, size_t(n) + 1, format, again);
        out_.resize(at + size_t(n));
    }
    va_end(again);
    out_ += '\n';
}

// Reading a device, or a word that a device's code looks at, has effects even when nobody wants the value.
static bool has_effect(const std::string& value) { return value.find("MIPS_") != std::string::npos || value.find("ctx.host") != std::string::npos; }

void Unit::write32(unsigned n, const std::string& value) {
    if (n) line("set32(ctx.r[%u], %s);", n, value.c_str());
    else if (has_effect(value)) line("(void)(%s);", value.c_str());
}
void Unit::write64(unsigned n, const std::string& value) {
    if (n) line("set64(ctx.r[%u], %s);", n, value.c_str());
    else if (has_effect(value)) line("(void)(%s);", value.c_str());
}

std::string Unit::place(uint32_t address) const {
    if (layout) return layout->place(function.section, address);
    char text[16];
    std::snprintf(text, sizeof text, "0x%08Xu", address);
    return text;
}

std::string Unit::relocated(const Instruction& i, RelocationType half) const {
    if (!layout) return "";
    const ProgramRelocation* r = layout->relocation(function.section, i.address);
    return r && r->type == half && layout->moves(*r) ? layout->place_in(r->target_section, r->target_offset) : "";
}

std::string Unit::address(const Instruction& i) const {
    const std::string base = read32(i.rs());
    if (const std::string whole = relocated(i, RelocationType::low16); !whole.empty()) return base + " + MIPS_LOW16(" + whole + ")";
    if (i.imm() == 0) return base;
    char offset[24];
    std::snprintf(offset, sizeof offset, " + 0x%Xu", unsigned(i.simm()));
    return base + offset;
}

Place Unit::where(const Instruction& i) const {
    if (config.device_accesses.count(i.address)) return Place::device;
    if (!relocated(i, RelocationType::low16).empty()) return Place::memory;
    if (i.rs() == 0) return place_of(profile, uint32_t(i.simm()));
    if (constants && i.rs() != late_register) {
        const Constants::Known& known = constants->of(i.rs());
        if (known.kind == Constants::Kind::number) return place_of(profile, known.value + uint32_t(i.simm()));
        if (known.kind == Constants::Kind::section) return Place::memory;
    }
    return i.rs() == 29 || i.rs() == 28 ? Place::memory : Place::anywhere;
}

std::string Unit::load(const Instruction& i, unsigned bits) const {
    const Place place = where(i);
    const std::string at = address(i), width = std::to_string(bits);
    if (place == Place::device) return bits == 128 ? "ctx.host->device_read128(ctx, (" + at + ") & ~15u)" : "MIPS_DEVICE_LOAD(uint" + width + "_t, " + at + ")";
    return (place == Place::memory ? "MIPS_RAM_LOAD_U" : "MIPS_LOAD_U") + width + "(" + at + ")";
}
std::string Unit::store(const Instruction& i, unsigned bits, const std::string& value) const {
    const Place place = where(i);
    const std::string at = address(i), width = std::to_string(bits);
    if (place == Place::device) return bits == 128 ? "ctx.host->device_write128(ctx, (" + at + ") & ~15u, " + value + ")" : "MIPS_DEVICE_STORE(uint" + width + "_t, " + at + ", " + value + ")";
    return (place == Place::memory ? "MIPS_RAM_STORE_U" : "MIPS_STORE_U") + width + "(" + at + ", " + value + ")";
}

}  // namespace nue::legacy::mips::recomp
