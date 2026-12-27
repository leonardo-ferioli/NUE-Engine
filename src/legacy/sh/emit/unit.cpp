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

std::string Unit::pc_address(const Instruction& i) const {
    char text[48];
    std::snprintf(text, sizeof text, "0x%08Xu", unsigned(i.target_from(slot_pc ? slot_pc : i.address)));
    if (slot_target.empty()) return text;
    // The program counter of a slot is the destination + 2.
    const unsigned distance = i.displacement();
    if (i.op == Op::mov_w_pc) return "(" + slot_target + " + " + std::to_string(distance + 2) + "u)";
    return "(((" + slot_target + " + 2u) & ~3u) + " + std::to_string(distance) + "u)";
}

// Bytes that the project calls ignored are changed by the program before they run: what the file has there means nothing.
static bool overlaps(const std::vector<ProgramRange>& ranges, uint32_t address, uint32_t bytes) {
    for (const ProgramRange& r : ranges) if (address - r.address < r.size || r.address - address < bytes) return true;
    return false;
}

std::string Unit::literal(const Instruction& i, uint32_t slot) const {
    const bool wide = i.op == Op::mov_l_pc;
    const auto read = [&](const std::string& address) { return wide ? "SH_LOAD_U32(" + address + ")" : "uint32_t(int32_t(int16_t(SH_LOAD_U16(" + address + "))))"; };
    if (!slot && !slot_target.empty()) return read(pc_address(i));
    const uint32_t address = i.target_from(slot ? slot : i.address);
    const ProgramSection& s = program.sections[function.section];
    const SectionConfig* c = config.section(s.name);
    const bool changes = analysis.changing_literals.count({function.section, address}) || (c && (c->literals_change || c->changing_literals.count(address) || overlaps(c->ignored, address, wide ? 4 : 2))) ||
                         overlaps(s.ignored, address, wide ? 4 : 2);
    char text[16];
    uint16_t half = 0;
    uint32_t word = 0;
    if (!changes && wide && program.read_word(function.section, address, &word)) std::snprintf(text, sizeof text, "0x%08Xu", unsigned(word));
    else if (!changes && !wide && program.read_half(function.section, address, &half)) std::snprintf(text, sizeof text, "0x%08Xu", unsigned(int32_t(int16_t(half))));
    else { std::snprintf(text, sizeof text, "0x%08Xu", unsigned(address)); return read(text); }
    return text;
}

}  // namespace nue::legacy::sh::recomp
