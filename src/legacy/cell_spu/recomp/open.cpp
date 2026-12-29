// The program as it lies in the local store after the console has loaded it: from a program file, or from the bytes of a piece of code without one.
#include "nue_legacy/cell_spu/runtime.hpp"
#include "recomp/unit.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace nue::legacy::cell_spu::tool {
namespace {
bool fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}
void mark(Program& p, uint32_t address, uint32_t bytes) {               // only words that are there as a whole
    for (uint32_t at = (address + 3) & ~3u; at + 4 <= address + bytes; at += 4) p.there.set(at / 4);
}
// A name for C++ from the name of a file.
std::string name_from(const std::string& from) {
    std::string name;
    for (const char c : from) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'), digit = c >= '0' && c <= '9';
        if (digit && name.empty()) name = "spu_";
        name += letter || digit ? c : '_';
    }
    return name.empty() ? "spu" : name;
}

bool take_elf(Unit& u, std::span<const uint8_t> file, std::string* error) {
    SPUElf elf;
    if (!read_elf(file, elf)) return fail(error, "a damaged program file, or one for another processor");
    if (u.options.address) return fail(error, "address is for raw images: this file has addresses of its own");
    Program& p = u.program;
    uint32_t n = 0, used = 0;
    for (const SPUSegment& s : elf.segments) {
        if (s.type == 4) continue;
        const bool copies = s.type == 1;
        // What the file holds counts, and the zeros behind it go with it.
        const uint32_t number = copies ? n++ : n ? n - 1 : 0;
        if (!u.options.segments.empty() && !u.options.segments.contains(number)) continue;
        if (copies) {
            std::memcpy(p.memory.data() + s.address, file.data() + s.offset, s.size);
            mark(p, s.address, s.size);
            ++used;
        } else {
            std::memset(p.memory.data() + s.address, int(s.fill), s.size);
            for (uint32_t at = s.address & ~3u; at < s.address + s.size; at += 4) p.there.reset(at / 4);
        }
    }
    if (!used || (!u.options.segments.empty() && *u.options.segments.rbegin() >= n)) return fail(error, "segments: the file has " + std::to_string(n) + ", counted from 0");
    p.entry = elf.entry;
    read_symbols(file, p.symbols);
    return true;
}

bool take_raw(Unit& u, std::span<const uint8_t> file, std::string* error) {
    if (!u.options.address && !u.options.relocatable) return fail(error, "no program file: a raw image needs address, or relocatable = true");
    if (!u.options.segments.empty()) return fail(error, "segments are those of a program file, and this is a raw image");
    const uint32_t address = u.options.address.value_or(0);
    if (file.empty() || file.size() > kLocalStore - address) return fail(error, "a raw image of " + std::to_string(file.size()) + " bytes does not lie in the local store");
    std::copy(file.begin(), file.end(), u.program.memory.begin() + address);
    mark(u.program, address, uint32_t(file.size()));
    u.program.entry = address;
    return true;
}
}  // namespace

uint32_t Program::word(uint32_t address) const {
    const uint8_t* const b = memory.data() + address;
    return uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3];
}

bool take_program(Unit& u, std::span<const uint8_t> file, std::string* error) {
    Program& p = u.program;
    p = {};
    p.memory.assign(kLocalStore, 0);
    static constexpr uint8_t begin[4] = {0x7F, 'E', 'L', 'F'};
    const bool elf = file.size() >= sizeof begin && std::memcmp(file.data(), begin, sizeof begin) == 0;
    if (!(elf ? take_elf(u, file, error) : take_raw(u, file, error))) return false;
    if (u.options.entry) p.entry = *u.options.entry;
    if (u.options.end) for (uint32_t at = *u.options.end; at < kLocalStore; at += 4) p.there.reset(at / 4);
    p.name = u.options.name.empty() ? name_from(u.options.file.stem().string()) : u.options.name;
    return true;
}

bool open_program(Unit& u, std::string* error) {
    std::ifstream in(u.options.file, std::ios::binary);
    if (!in) return fail(error, "there is no file " + u.options.file.string());
    const std::vector<char> text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string what;
    if (take_program(u, {reinterpret_cast<const uint8_t*>(text.data()), text.size()}, &what)) return true;
    return fail(error, u.options.file.string() + ": " + what);
}

std::string Unit::place(uint32_t address) const {
    char text[32];
    std::snprintf(text, sizeof text, options.relocatable ? "base + 0x%Xu" : "0x%X", unsigned(offset(address)));
    return text;
}

}  // namespace nue::legacy::cell_spu::tool
