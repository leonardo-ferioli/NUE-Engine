// The code of an object file that GNU as wrote for a big-endian PowerPC: the bytes of .text, with the branches filled in that the assembler left to a linker.
#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

class ObjectFile {
public:
    explicit ObjectFile(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        const std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        file_.assign(raw.begin(), raw.end());
    }
    // false: `error` says why.
    bool text(std::vector<uint8_t>& code, std::string& error) {
        if (file_.size() < 64 || std::memcmp(file_.data(), "\x7F" "ELF", 4) != 0 || file_[5] != 2) return error = "no big-endian ELF file", false;
        wide_ = file_[4] == 2;
        const uint64_t table = field(0, 32, 40, 4, 8);
        const uint32_t size = uint32_t(number(wide_ ? 58 : 46, 2)), count = uint32_t(number(wide_ ? 60 : 48, 2)), names = uint32_t(number(wide_ ? 62 : 50, 2));
        if (names >= count) return error = "no names of sections", false;
        for (uint32_t n = 0; n < count; ++n) sections_.push_back(read_section(table + uint64_t(n) * size));
        uint32_t code_section = 0;
        for (uint32_t n = 0; n < count; ++n) {
            const uint64_t at = sections_[names].offset + sections_[n].name;
            if (at < file_.size() && std::strcmp(reinterpret_cast<const char*>(file_.data() + at), ".text") == 0) code_section = n;
        }
        if (code_section == 0) return error = "no .text", false;
        const Section& s = sections_[code_section];
        if (s.offset + s.size > file_.size()) return error = ".text is cut short", false;
        code.assign(file_.begin() + ptrdiff_t(s.offset), file_.begin() + ptrdiff_t(s.offset + s.size));
        for (const Section& r : sections_)
            if ((r.type == 4 || r.type == 9) && r.info == code_section && !relocate(code, r, code_section, error)) return false;
        return true;
    }

private:
    struct Section { uint32_t name = 0, type = 0, link = 0, info = 0; uint64_t offset = 0, size = 0; };
    uint64_t number(uint64_t at, uint32_t bytes) const {
        uint64_t v = 0;
        for (uint32_t k = 0; k < bytes; ++k) v = v << 8 | (at + k < file_.size() ? file_[size_t(at + k)] : 0);
        return v;
    }
    // A field that lies elsewhere, and is wider, in the 64-bit format.
    uint64_t field(uint64_t base, uint32_t at32, uint32_t at64, uint32_t bytes32, uint32_t bytes64) const { return wide_ ? number(base + at64, bytes64) : number(base + at32, bytes32); }
    Section read_section(uint64_t at) const {
        return {uint32_t(number(at, 4)), uint32_t(number(at + 4, 4)), uint32_t(field(at, 24, 40, 4, 4)), uint32_t(field(at, 28, 44, 4, 4)), field(at, 16, 24, 4, 8), field(at, 20, 32, 4, 8)};
    }
    bool relocate(std::vector<uint8_t>& code, const Section& r, uint32_t code_section, std::string& error) const {
        if (r.type != 4) return error = "relocations without addends", false;
        const Section& symbols = sections_[r.link];
        const uint32_t entry = wide_ ? 24 : 12, symbol_bytes = wide_ ? 24 : 16;
        for (uint64_t at = r.offset; at < r.offset + r.size; at += entry) {
            const uint64_t where = field(at, 0, 0, 4, 8), info = field(at, 4, 8, 4, 8), addend = field(at, 8, 16, 4, 8);
            const uint32_t type = uint32_t(wide_ ? info & 0xFFFFFFFFu : info & 0xFF);
            const uint64_t symbol = symbols.offset + (wide_ ? info >> 32 : info >> 8) * symbol_bytes;
            const uint32_t section = uint32_t(field(symbol, 14, 6, 2, 2));
            const uint32_t mask = type == 10 ? 0x03FFFFFCu : type == 11 ? 0xFFFCu : 0;            // R_PPC_REL24, R_PPC_REL14, with the same numbers in both formats
            if (mask == 0 || section != code_section || where + 4 > code.size())
                return error = "a relocation of type " + std::to_string(type) + " at " + std::to_string(where) + " in section " + std::to_string(section), false;
            const uint32_t distance = uint32_t(field(symbol, 4, 8, 4, 8) + addend - where);
            uint8_t* p = code.data() + where;
            const uint32_t word = (uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]) & ~mask, filled = word | (distance & mask);
            for (int k = 0; k < 4; ++k) p[k] = uint8_t(filled >> (24 - 8 * k));
        }
        return true;
    }

    std::vector<uint8_t> file_;
    std::vector<Section> sections_;
    bool wide_ = false;
};

}  // namespace nue::legacy::ppc::test
