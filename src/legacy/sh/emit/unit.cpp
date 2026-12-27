#include "emit/unit.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::sh::recomp {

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

std::string Unit::load(const std::string& address, unsigned bits) const { return std::string(function.inner ? "SH_INNER_LOAD_U" : "SH_LOAD_U") + std::to_string(bits) + "(" + address + ")"; }
std::string Unit::store(const std::string& address, unsigned bits, const std::string& value) const {
    return std::string(function.inner ? "SH_INNER_STORE_U" : "SH_STORE_U") + std::to_string(bits) + "(" + address + ", " + value + ")";
}

std::string Unit::literal(const Instruction& i, uint32_t slot) const {
    const uint32_t address = i.target_from(slot ? slot : i.address);
    const bool wide = i.op == Op::mov_l_pc;
    const SectionConfig* c = config.section(program.sections[function.section].name);
    const bool changes = analysis.changing_literals.count({function.section, address}) || (c && (c->literals_change || c->changing_literals.count(address)));
    char text[80];
    uint16_t half = 0;
    uint32_t word = 0;
    if (!changes && wide && program.read_word(function.section, address, &word)) std::snprintf(text, sizeof text, "0x%08Xu", word);
    else if (!changes && !wide && program.read_half(function.section, address, &half)) std::snprintf(text, sizeof text, "0x%08Xu", uint32_t(int32_t(int16_t(half))));
    else std::snprintf(text, sizeof text, wide ? "SH_LOAD_U32(0x%08Xu)" : "uint32_t(int32_t(int16_t(SH_LOAD_U16(0x%08Xu))))", address);
    return text;
}

}  // namespace nue::legacy::sh::recomp
