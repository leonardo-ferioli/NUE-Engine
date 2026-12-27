// Which instructions are in a block of memory, and into which pieces it is cut.
//
// From the first byte, and from every place that something jumps to or calls, both ways at conditions: that is code for sure. What lies between is tried from its first byte on, because the configuration or a trace said
// that the block is code, but in pieces of its own: if it was data after all, and changes, nobody notices.
#include "emit/ram.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>

namespace nue::legacy::sm83::recomp {
namespace {

using Code = std::map<uint16_t, isa::Instruction>;                 // by offset in the block

// Where other memory begins: cartridge memory behind video memory, work memory, its second half, whose bank changes, the echo of both, object memory. No piece lies across: what is behind such an address can become
// something else while the code before it runs on.
constexpr uint32_t kBorders[] = {0xA000, 0xC000, 0xD000, 0xE000, 0xF000, 0xFE00};
bool across(uint32_t from, uint32_t to) { return std::any_of(std::begin(kBorders), std::end(kBorders), [&](uint32_t b) { return from < b && b < to; }); }          // the bytes [from, to)

// Control can come to the instruction behind it, some time.
bool can_go_on(const isa::Instruction& i) { return (i.flags & isa::kConditional) || !(i.flags & (isa::kJump | isa::kReturn)); }

class Block {
public:
    explicit Block(const RamCode& ram) : ram_(ram) {}
    size_t size() const { return ram_.bytes.size(); }
    uint32_t address(size_t n) const { return uint32_t(ram_.address) + uint32_t(n); }

    // Null: no instruction, or one whose opcode the program writes.
    std::optional<isa::Instruction> decode(size_t n) const {
        uint8_t b[3] = {};
        for (size_t k = 0; k < 3 && n + k < size(); ++k) b[k] = ram_.bytes[n + k];
        const isa::Instruction i = isa::decode(uint16_t(address(n)), b);
        if (!(i.flags & isa::kExists) || n + i.length > size()) return {};
        if (changes(n) || ((i.opcode & 0x100) && changes(n + 1))) return {};
        return i;
    }
    bool changes(size_t n) const { return ram_.changes.count(uint16_t(n)) != 0; }
    // The address that a jump or a call names, unless the program changes it.
    static bool names_target(const isa::Instruction& i) { return (i.flags & (isa::kJump | isa::kCall)) && !(i.flags & isa::kIndirect); }
    std::optional<uint16_t> target(size_t n, const isa::Instruction& i) const {
        if (!names_target(i)) return {};
        for (size_t k = 1; k < i.length; ++k) if (changes(n + k)) return {};
        return i.target();
    }
    std::optional<size_t> inside(uint32_t to) const { return to >= ram_.address && to - ram_.address < size() ? std::optional<size_t>(to - ram_.address) : std::nullopt; }

    void follow(size_t from) {
        std::vector<size_t> open{from};
        while (!open.empty()) {
            size_t n = open.back();
            open.pop_back();
            while (n < size() && seen_.insert(n).second) {
                const std::optional<isa::Instruction> i = decode(n);
                if (!i) break;
                keep(sure, n, *i);
                if (const std::optional<uint16_t> to = target(n, *i)) if (const std::optional<size_t> t = inside(*to)) open.push_back(*t);
                if (!can_go_on(*i)) break;
                n += i->length;
            }
        }
    }
    void try_the_rest() {
        std::vector<uint8_t> taken(size());
        for (const auto& [n, i] : sure) for (size_t k = 0; k < i.length; ++k) taken[n + k] = 1;
        for (size_t n = 0; n < size();) {
            const std::optional<isa::Instruction> i = taken[n] ? std::nullopt : decode(n);
            if (!i || std::any_of(taken.begin() + std::ptrdiff_t(n), taken.begin() + std::ptrdiff_t(n + i->length), [](uint8_t t) { return t != 0; })) { ++n; continue; }
            keep(tried, n, *i);
            n += i->length;
        }
    }

    Code sure, tried;
    std::set<uint16_t> across_a_border;                            // addresses

private:
    void keep(Code& code, size_t n, const isa::Instruction& i) {
        if (across(address(n), address(n) + i.length)) across_a_border.insert(uint16_t(address(n)));
        else code.emplace(uint16_t(n), i);
    }

    const RamCode& ram_;
    std::set<size_t> seen_;
};

// Ranges of offsets that belong together: instructions that follow each other or jump to each other, and the ones whose bytes overlap. A gap inside is not compared.
std::vector<std::pair<size_t, size_t>> ranges(const Block& block, const Code& code, bool jumps) {
    std::vector<std::pair<size_t, size_t>> all;
    const auto together = [&](size_t from, size_t to) { if (!across(block.address(from), block.address(to))) all.push_back({from, to}); };
    for (const auto& [n, i] : code) {
        const size_t next = size_t(n) + i.length;
        all.push_back({n, next});
        if (can_go_on(i) && next < block.size() && code.count(uint16_t(next))) together(n, next + 1);
        if (!jumps) continue;
        const std::optional<uint16_t> to = block.target(n, i);
        const std::optional<size_t> t = to ? block.inside(*to) : std::nullopt;
        if (t && !(i.flags & isa::kCall) && code.count(uint16_t(*t))) together(std::min<size_t>(n, *t), std::max(next, *t + 1));
    }
    std::sort(all.begin(), all.end());
    std::vector<std::pair<size_t, size_t>> out;
    for (const auto& r : all) {
        if (!out.empty() && r.first < out.back().second) out.back().second = std::max(out.back().second, r.second);
        else out.push_back(r);
    }
    return out;
}

// By address, and the longer one first: it leaves less often.
bool first_of_two(const RamPiece& a, const RamPiece& b) {
    if (a.address != b.address) return a.address < b.address;
    if (a.bytes.size() != b.bytes.size()) return a.bytes.size() > b.bytes.size();
    return std::tie(a.bytes, a.mask, a.wram_bank) < std::tie(b.bytes, b.mask, b.wram_bank);
}

RamPiece piece(const RamCode& ram, Code::const_iterator first, Code::const_iterator last) {
    const size_t from = first->first;
    size_t to = from;
    for (auto i = first; i != last; ++i) to = std::max(to, size_t(i->first) + i->second.length);
    RamPiece p;
    p.address = uint16_t(ram.address + from);
    p.wram_bank = ram.wram_bank;
    p.bytes.assign(to - from, 0);
    p.mask.assign(to - from, 0);
    for (auto i = first; i != last; ++i) {
        for (size_t k = i->first; k < size_t(i->first) + i->second.length; ++k) {
            if (ram.changes.count(uint16_t(k))) continue;
            p.bytes[k - from] = ram.bytes[k];
            p.mask[k - from] = 0xFF;
        }
        p.code.emplace(uint16_t(i->first - from), i->second);
    }
    return p;
}

void cut(const RamCode& ram, const Block& block, const Code& code, bool jumps, const RamLimits& limits, std::vector<RamPiece>& out) {
    for (const auto& [from, to] : ranges(block, code, jumps)) {
        auto first = code.lower_bound(uint16_t(from));
        size_t end = from;
        unsigned count = 0;
        for (auto i = first; i != code.end() && i->first < to; ++i) {
            if (count >= limits.instructions && i->first >= end) {                    // between two instructions
                out.push_back(piece(ram, first, i));
                first = i;
                count = 0;
            }
            end = std::max(end, size_t(i->first) + i->second.length);
            ++count;
        }
        out.push_back(piece(ram, first, code.lower_bound(uint16_t(to))));
    }
}

}  // namespace

std::vector<RamPiece> ram_pieces(const Config& config, const Analysis& analysis, std::set<uint16_t>* across_a_border, const RamLimits& limits) {
    std::set<uint16_t> entries;                                    // places in memory that something names
    for (const auto& [where, site] : analysis.code) if (Block::names_target(site.instruction) && site.instruction.target() >= 0x8000) entries.insert(site.instruction.target());
    std::vector<Block> blocks;
    for (const RamCode& ram : config.ram_code) {
        blocks.emplace_back(ram);
        blocks.back().follow(0);
    }
    for (size_t before = size_t(-1); before != entries.size();) {  // what one block calls in another can call the next one
        before = entries.size();
        for (Block& b : blocks) {
            for (uint16_t e : entries) if (const std::optional<size_t> n = b.inside(e)) b.follow(*n);
            for (const auto& [n, i] : b.sure) {
                const std::optional<uint16_t> to = b.target(n, i);
                if (to && *to >= 0x8000) entries.insert(*to);
            }
        }
    }

    std::vector<RamPiece> all;
    for (size_t k = 0; k < blocks.size(); ++k) {
        blocks[k].try_the_rest();
        cut(config.ram_code[k], blocks[k], blocks[k].sure, true, limits, all);
        cut(config.ram_code[k], blocks[k], blocks[k].tried, false, limits, all);
        if (across_a_border) across_a_border->insert(blocks[k].across_a_border.begin(), blocks[k].across_a_border.end());
    }
    std::stable_sort(all.begin(), all.end(), first_of_two);
    std::vector<RamPiece> out;
    for (RamPiece& p : all) {                                      // what is given twice is there once
        if (!out.empty() && !first_of_two(out.back(), p)) out.back().code.insert(p.code.begin(), p.code.end());
        else out.push_back(std::move(p));
    }
    return out;
}

}  // namespace nue::legacy::sm83::recomp
