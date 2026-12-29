// Makes the files that the loader reads: an executable from its header's fields, and a disc.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct ExeFields {
    uint32_t pc = 0x80010008, gp = 0x80018000, address = 0x80010000, size = 0x800, zero_address = 0, zero_size = 0, stack = 0x801FFFF0, stack_offset = 0;
};

inline void put32(std::vector<uint8_t>& bytes, size_t at, uint32_t v) { for (unsigned i = 0; i < 4; ++i) bytes[at + i] = uint8_t(v >> (8 * i)); }

// The offsets are those of the format's description (psx-spx, "PS-X EXE"). The image: byte n is n * 7 + 1, and so is never what is around it.
inline std::vector<uint8_t> make_exe(const ExeFields& f, const std::vector<uint8_t>& image = {}) {
    std::vector<uint8_t> file(0x800 + (image.empty() ? f.size : image.size()));
    std::memcpy(file.data(), "PS-X EXE", 8);
    put32(file, 0x10, f.pc);
    put32(file, 0x14, f.gp);
    put32(file, 0x18, f.address);
    put32(file, 0x1C, f.size);
    put32(file, 0x28, f.zero_address);
    put32(file, 0x2C, f.zero_size);
    put32(file, 0x30, f.stack);
    put32(file, 0x34, f.stack_offset);
    if (image.empty()) for (size_t n = 0x800; n < file.size(); ++n) file[n] = uint8_t((n - 0x800) * 7 + 1);
    else std::memcpy(file.data() + 0x800, image.data(), image.size());
    return file;
}

inline std::vector<uint8_t> bytes_of(const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); }
