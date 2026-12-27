#include "emit/unit.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::mips::recomp {

void Unit::line(const char* format, ...) {
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    const int n = std::vsnprintf(nullptr, 0, format, args);
    va_end(args);
    out_ += "    ";
    if (n > 0) {
        const size_t at = out_.size();
        out_.resize(at + size_t(n) + 1);
        std::vsnprintf(out_.data() + at, size_t(n) + 1, format, again);
        out_.resize(at + size_t(n));
    }
    va_end(again);
    out_ += '\n';
}

void Unit::write32(unsigned n, const std::string& value) {
    if (n) line("set32(ctx.r[%u], %s);", n, value.c_str());
    else if (value.find("MIPS_") != std::string::npos) line("(void)(%s);", value.c_str());          // the access still happens: it may be a device
}
void Unit::write64(unsigned n, const std::string& value) {
    if (n) line("set64(ctx.r[%u], %s);", n, value.c_str());
    else if (value.find("MIPS_") != std::string::npos) line("(void)(%s);", value.c_str());
}

std::string Unit::address(const Instruction& i) const {
    const std::string base = read32(i.rs());
    if (i.imm() == 0) return base;
    char offset[24];
    std::snprintf(offset, sizeof offset, " + 0x%Xu", unsigned(i.simm()));
    return base + offset;
}

// Through sp or gp an address is memory on all four consoles. Constant addresses and the configuration's list are for the package that writes the memory group.
static bool known_memory(const Instruction& i) { return i.rs() == 29 || i.rs() == 28; }

std::string Unit::load(const Instruction& i, unsigned bits) const {
    if (config.device_accesses.count(i.address)) return "MIPS_DEVICE_LOAD(uint" + std::to_string(bits) + "_t, " + address(i) + ")";
    return std::string(known_memory(i) ? "MIPS_RAM_LOAD_U" : "MIPS_LOAD_U") + std::to_string(bits) + "(" + address(i) + ")";
}
std::string Unit::store(const Instruction& i, unsigned bits, const std::string& value) const {
    if (config.device_accesses.count(i.address)) return "MIPS_DEVICE_STORE(uint" + std::to_string(bits) + "_t, " + address(i) + ", " + value + ")";
    return std::string(known_memory(i) ? "MIPS_RAM_STORE_U" : "MIPS_STORE_U") + std::to_string(bits) + "(" + address(i) + ", " + value + ")";
}

}  // namespace nue::legacy::mips::recomp
