#include "a64/analyse/memory.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {

Memory::Memory(const Program& program) : program_(program) {
    pointers_.reserve(program.pointers.size());
    for (const Pointer& p : program.pointers) pointers_.emplace_back(p.at, p.target);
    std::sort(pointers_.begin(), pointers_.end());
    for (size_t k = 0; k < program.imports.size(); ++k) imports_.emplace_back(program.imports[k].slot, int(k));
    std::sort(imports_.begin(), imports_.end());
}

bool Memory::inside(uint64_t address) const {
    if (address < kImage) return false;
    const uint64_t offset = address - kImage;
    for (const Segment& s : program_.segments) if (offset >= s.address && offset - s.address <= std::max<uint64_t>(s.size, s.bytes.size())) return true;
    return false;
}

std::optional<uint64_t> Memory::constant(uint64_t address, uint32_t bytes) const {
    if (address < kImage) return {};
    const uint64_t offset = address - kImage;
    const Segment* const s = program_.find(offset);
    if (!s || s->write) return {};
    const std::span<const uint8_t> b = program_.bytes(offset, bytes);
    if (b.size() != bytes) return {};
    const auto touched = [&](const auto& list) {                                            // each of them is 8 bytes long
        const auto it = std::upper_bound(list.begin(), list.end(), offset + bytes - 1, [](uint64_t v, const auto& e) { return v < e.first; });
        return it != list.begin() && std::prev(it)->first + 8 > offset;
    };
    if (touched(pointers_) || touched(imports_)) return {};
    uint64_t v = 0;
    for (size_t i = b.size(); i-- > 0;) v = v << 8 | b[i];
    return v;
}

std::optional<uint32_t> Memory::pointer(uint64_t address) const {
    if (address < kImage) return {};
    const auto it = std::lower_bound(pointers_.begin(), pointers_.end(), std::pair<uint64_t, uint64_t>(address - kImage, 0));
    if (it == pointers_.end() || it->first != address - kImage || it->second > 0xFFFFFFFF) return {};
    return uint32_t(it->second);
}

int Memory::import(uint64_t offset) const {
    const auto it = std::lower_bound(imports_.begin(), imports_.end(), std::pair<uint64_t, int>(offset, -1));
    return it == imports_.end() || it->first != offset ? -1 : it->second;
}

}  // namespace nue::legacy::arm::tool::a64::find
