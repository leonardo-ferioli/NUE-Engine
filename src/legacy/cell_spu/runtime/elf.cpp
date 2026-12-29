// The program file of an SPU: ELF of 32 bits, big-endian, for machine 23. Only its program headers count, as for the console's kernel: games strip the rest.
//
// A header of type 1 is a piece of the program: the bytes in the file, and zeros behind them. One of type 4 is the note with the program's name. The kernel refuses a file with
// any other, and so does this.
#include "nue_legacy/cell_spu/runtime.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::cell_spu {
namespace {
constexpr uint32_t kHeader = 52, kProgramHeader = 32, kSectionHeader = 40, kSpu = 23, kNoBits = 8;
constexpr uint32_t kNameAt = 0x14, kNameBytes = 32;                     // in the note: behind three words and "SPUNAME"
enum SegmentType : uint32_t { kCopy = 1, kFill = 2, kInformation = 4 };

class File {
public:
    explicit File(std::span<const uint8_t> bytes) : bytes_(bytes) {}
    uint32_t half(size_t at) const { return uint32_t(bytes_[at]) << 8 | bytes_[at + 1]; }
    uint32_t word(size_t at) const { return half(at) << 16 | half(at + 2); }
    bool holds(uint64_t at, uint64_t size) const { return at <= bytes_.size() && size <= bytes_.size() - at; }
    const uint8_t* at(size_t offset) const { return bytes_.data() + offset; }

    bool is_program() const {
        static constexpr uint8_t begin[6] = {0x7F, 'E', 'L', 'F', 1, 2};                        // 32 bits, big-endian
        return holds(0, kHeader) && std::memcmp(at(0), begin, sizeof begin) == 0 && half(16) == 2 && half(18) == kSpu;
    }
private:
    std::span<const uint8_t> bytes_;
};

struct ProgramHeader {
    uint32_t type, offset, address, in_file, in_memory;
    ProgramHeader(const File& f, size_t at) : type(f.word(at)), offset(f.word(at + 4)), address(f.word(at + 8)), in_file(f.word(at + 16)), in_memory(f.word(at + 20)) {}
};

void read_name(const File& f, const ProgramHeader& note, char (&name)[33]) {
    static constexpr uint8_t begin[kNameAt] = {0, 0, 0, 8, 0, 0, 0, kNameBytes, 0, 0, 0, 1, 'S', 'P', 'U', 'N', 'A', 'M', 'E', 0};
    if (note.in_file < kNameAt + kNameBytes || std::memcmp(f.at(note.offset), begin, sizeof begin) != 0) return;
    std::memcpy(name, f.at(note.offset + kNameAt), kNameBytes);
}

bool read(const File& f, SPUElf& elf) {
    if (!f.is_program()) return false;
    elf.entry = f.word(24);
    const uint32_t headers = f.word(28), count = f.half(44);
    if (elf.entry >= kLocalStore || elf.entry % 4 || f.half(42) != kProgramHeader || !f.holds(headers, uint64_t(count) * kProgramHeader)) return false;
    bool program = false;
    for (uint32_t n = 0; n < count; ++n) {
        const ProgramHeader h(f, headers + size_t(n) * kProgramHeader);
        if (h.in_file && !f.holds(h.offset, h.in_file)) return false;               // without bytes, the offset may be anything
        if (h.type == 4) {
            if (h.in_file >= kNameAt + kNameBytes) elf.segments.push_back({kInformation, 0, kNameBytes, h.offset + kNameAt, 0});
            read_name(f, h, elf.name);
            continue;
        }
        if (h.type != 1 || h.in_file > h.in_memory || h.address > kLocalStore || h.in_memory > kLocalStore - h.address) return false;
        if (h.in_file) elf.segments.push_back({kCopy, h.address, h.in_file, h.offset, 0});
        if (h.in_memory > h.in_file) elf.segments.push_back({kFill, h.address + h.in_file, h.in_memory - h.in_file, 0, 0});
        program = program || h.in_file;
    }
    return program;
}

// Where the sections end, for a file that still has them: with the symbols, which no program header names. The first header of the table is all zero, or this is no table.
size_t end_of_sections(const File& f) {
    const uint32_t table = f.word(32), count = f.half(48);
    if (!table || !count || f.half(46) != kSectionHeader || !f.holds(table, uint64_t(count) * kSectionHeader)) return 0;
    static constexpr uint8_t zeros[kSectionHeader] = {};
    if (std::memcmp(f.at(table), zeros, sizeof zeros) != 0) return 0;
    size_t end = table + size_t(count) * kSectionHeader;
    for (uint32_t n = 1; n < count; ++n) {
        const size_t at = table + size_t(n) * kSectionHeader;
        const uint32_t type = f.word(at + 4), offset = f.word(at + 16), size = f.word(at + 20);
        if (type != kNoBits && f.holds(offset, size)) end = std::max(end, size_t(offset) + size);
    }
    return end;
}
}  // namespace

bool read_elf(std::span<const uint8_t> file, SPUElf& elf) {
    elf = {};
    SPUElf found;
    if (!read(File(file), found)) return false;
    elf = std::move(found);
    return true;
}

size_t elf_size(std::span<const uint8_t> from_header) {
    const File f(from_header);
    SPUElf elf;
    if (!f.is_program() || !read(f, elf)) return 0;
    size_t end = std::max(size_t(kHeader), f.word(28) + size_t(f.half(44)) * kProgramHeader);
    for (const SPUSegment& s : elf.segments) if (s.type != kFill) end = std::max(end, size_t(s.offset) + s.size);
    return std::max(end, end_of_sections(f));
}

}  // namespace nue::legacy::cell_spu
