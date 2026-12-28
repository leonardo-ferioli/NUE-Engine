// Programs of the vector units inside a file (programs.hpp). A game has them as packets for the VIF: a word MPG with the address and the number of instructions, then the instructions. Nothing marks such a word, so what
// follows it must be code; packets that go on where the one before ended are one piece. Assemblers also leave a section .vutext, with such packets or with nothing but the code.
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include "analyse/places.hpp"
#include "nue_legacy/mips/elf.hpp"

#include <algorithm>
#include <cstring>
#include <set>

namespace nue::legacy::ps2::vu_recomp {

namespace {

constexpr uint32_t kMscal = 0x14, kMscalf = 0x15, kMscnt = 0x17, kMpg = 0x4A;
constexpr unsigned kEnough = 4;                                  // so many instructions one after the other are no accident
constexpr size_t kGap = 256;                                     // between two packets of one piece: DMA tags, VIF words that do nothing

struct Piece {
    uint32_t begin = 0;
    std::vector<uint8_t> code;
    size_t file_end = 0;
};
struct Range { size_t begin, end; };

uint32_t word_at(std::span<const uint8_t> file, size_t at) {
    uint32_t w;
    std::memcpy(&w, file.data() + at, 4);
    return w;
}

bool is_code(std::span<const uint8_t> bytes, unsigned unit) {
    for (size_t at = 0; at + 8 <= bytes.size(); at += 8) {
        const uint32_t lower = word_at(bytes, at), upper = word_at(bytes, at + 4);
        if (upper >> 25 & 3) return false;                       // two bits that no instruction has
        const Instruction i = vu::decode(lower, upper);
        if (i.upper == Upper::unknown || i.lower == Lower::unknown || (unit == 0 && vu::only_unit1(i.lower))) return false;
    }
    return !bytes.empty();
}

bool inside(const std::vector<Range>& ranges, size_t at) {
    return std::any_of(ranges.begin(), ranges.end(), [at](const Range& r) { return at >= r.begin && at < r.end; });
}

unsigned find_packets(std::span<const uint8_t> file, size_t from, size_t to, unsigned unit, std::vector<Piece>& pieces) {
    unsigned found = 0;
    for (size_t at = (from + 3) & ~size_t(3); at + 12 <= to;) {
        const uint32_t w = word_at(file, at);
        const size_t pairs = w >> 16 & 255 ? w >> 16 & 255 : 256, bytes = pairs * 8;
        const uint32_t address = (w & 0xFFFF) * 8;
        const bool fits = (w >> 24 & 0x7F) == kMpg && address + bytes <= kCodeBytes[unit] && at + 4 + bytes <= to;
        const bool goes_on = fits && !pieces.empty() && address == pieces.back().begin + pieces.back().code.size() && at >= pieces.back().file_end && at - pieces.back().file_end <= kGap;
        if (!fits || (pairs < kEnough && !goes_on) || !is_code(file.subspan(at + 4, bytes), unit)) {
            at += 4;
            continue;
        }
        if (!goes_on) pieces.push_back({address, {}, 0});
        Piece& piece = pieces.back();
        const std::span<const uint8_t> code = file.subspan(at + 4, bytes);
        piece.code.insert(piece.code.end(), code.begin(), code.end());
        at += 4 + bytes;
        piece.file_end = at;
        ++found;
    }
    return found;
}

}  // namespace

ScanResult scan(std::span<const uint8_t> file, const ScanOptions& options) {
    ScanResult result;
    const unsigned unit = options.unit ? 1 : 0;
    std::vector<Piece> pieces;
    std::vector<Range> processor;                                // code of the console's processors: a branch there can look like a word for the VIF, and nothing else has a vcallms
    mips::ElfFile elf;
    std::string error;
    const bool is_elf = file.size() > 4 && word_at(file, 0) == 0x464C457F && mips::ElfFile::parse(file.data(), file.size(), &elf, &error);
    if (is_elf) {
        for (const mips::ElfSection& s : elf.sections) {
            constexpr uint32_t kNoBytes = 8, kInstructions = 4;                       // SHT_NOBITS, SHF_EXECINSTR
            if (s.type == kNoBytes || size_t(s.offset) + s.size > file.size()) continue;
            if (s.name.rfind(".vutext", 0) != 0) {
                if (s.flags & kInstructions) processor.push_back({s.offset, size_t(s.offset) + s.size});
                continue;
            }
            std::vector<Piece> packets;
            const std::span<const uint8_t> code = file.subspan(s.offset, s.size & ~7u);
            if (find_packets(file, s.offset, size_t(s.offset) + s.size, unit, packets) == 0 && is_code(code, unit) && code.size() <= kCodeBytes[unit]) {
                const uint32_t begin = s.addr + code.size() <= kCodeBytes[unit] ? s.addr & ~7u : 0;
                pieces.push_back({begin, {code.begin(), code.end()}, 0});
                ++result.sections;
            }
        }
    }
    result.packets = find_packets(file, 0, file.size(), unit, pieces);

    std::set<uint32_t> starts(options.starts.begin(), options.starts.end());
    for (size_t at = 0; at + 4 <= file.size(); at += 4) {
        const uint32_t w = word_at(file, at), command = w >> 24;
        const bool code = inside(processor, at);
        if (!code && command == kMscnt && (w & 0xFFFFFF) == 0) result.continues = true;
        if (!options.find_starts) continue;
        if (!code && (command == kMscal || command == kMscalf) && (w >> 16 & 255) == 0) starts.insert((w & 0xFFFF) * 8);
        if (unit == 0 && (code || processor.empty()) && (w & 0xFFE0003F) == 0x4A000038) starts.insert((w >> 6 & 0x7FFF) * 8);
    }

    std::set<std::string> names;
    for (const Piece& piece : pieces) {
        const auto add = [&](uint32_t start) {
            if (start < piece.begin || start - piece.begin >= piece.code.size() || start & 7) return;
            ProgramCode p;
            p.name = program_name(unit, start, piece.begin, piece.code);
            if (!names.insert(p.name).second) return;
            p.unit = unit;
            p.start = start;
            p.begin = piece.begin;
            p.code = piece.code;
            result.programs.push_back(std::move(p));
        };
        add(piece.begin);
        for (const uint32_t start : starts) add(start);
    }
    return result;
}

void add_continuations(std::vector<ProgramCode>& programs) {
    std::set<std::string> names;
    for (const ProgramCode& p : programs) names.insert(p.name);
    for (size_t n = 0; n < programs.size(); ++n) {
        const Code code(programs[n]);
        const Places places(code, programs[n].start, programs[n].targets);
        for (const uint32_t next : places.ends()) {
            const ProgramCode& from = programs[n];
            if (!code.known(next)) continue;
            ProgramCode p;
            p.name = program_name(from.unit, next, from.begin, from.code);
            if (!names.insert(p.name).second) continue;
            p.unit = from.unit;
            p.start = next;
            p.begin = from.begin;
            p.code = from.code;
            p.targets = from.targets;
            programs.push_back(std::move(p));                    // and `from` may be somewhere else now
        }
    }
}

}  // namespace nue::legacy::ps2::vu_recomp
