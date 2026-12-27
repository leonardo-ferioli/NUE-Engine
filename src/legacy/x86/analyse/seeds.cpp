// Functions that no call names. An executable of this console says nowhere which of its words are addresses, so any that could be one is looked at, the strongest evidence
// first: each function that is taken is followed before the next is judged, and may show that the next one lies inside an instruction. An address in bytes that nobody read
// waits, when nothing there looks like a beginning, until the gaps are filled: a number by chance would otherwise break the function it falls into. After
// `Analysis::SeedPointers` and `GapFill` of XboxXBERecomp (see passes.hpp), adapted.
#include "analyse/guess.hpp"

#include <initializer_list>
#include <iterator>

namespace nue::legacy::x86::tool {
namespace {
enum class Evidence {
    Array,                                              // one of several addresses in a row: wherever it points
    Immediate,                                          // push or mov of it: what stands before has to end
    Number,                                             // could be anything
};

// As compilers begin a function: push ebp; mov ebp, esp - the two bytes for patches before it - sub esp, n - the record of a function with exceptions.
bool has_a_prologue(std::span<const uint8_t> b) {
    const auto is = [&](std::initializer_list<int> want) {
        size_t n = 0;
        for (const int w : want) if (n >= b.size() || b[n++] != w) return false;
        return true;
    };
    return is({0x55, 0x8B, 0xEC}) || is({0x55, 0x89, 0xE5}) || is({0x8B, 0xFF, 0x55}) || is({0x83, 0xEC}) || is({0x81, 0xEC}) || is({0x6A, 0xFF, 0x68});
}

// Takes the address as a function's when what is there can be one. `late`: also when only the evidence says that something begins there.
bool adopt(Discovery& found, uint32_t address, Start start, Evidence evidence, bool late) {
    if (found.unit.options.host_functions.contains(address) || !found.is_code(address)) return false;
    const auto known = found.starts.find(address);
    if (known != found.starts.end() && known->second <= start) return false;
    if (evidence != Evidence::Array && !follows_an_end(found, address)) return false;
    if (known != found.starts.end()) {                  // found in a gap, and now something names it
        known->second = start;
        return false;
    }
    if (evidence == Evidence::Number && reads_as_text(found.unit.program, address)) return false;
    if (found.at(address) == Discovery::Unknown) {
        const Program& program = found.unit.program;
        if (!late && !(follows_an_end(found, address) && (address % 16 == 0 || has_a_prologue(program.bytes(address, 3))))) return false;
        if (!reads_as_code(found, address, evidence == Evidence::Number)) return false;
    }
    found.add(address, start);
    found.follow();
    return true;
}

uint32_t word(std::span<const uint8_t> b) { return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24; }

// Addresses in a row, at least so many, where an instruction said that a table is. In a code section (linkers put constant data there when they are told to join the two)
// these bytes are data from now on.
bool adopt_array(Discovery& found, uint32_t address, size_t least) {
    const Program& program = found.unit.program;
    std::vector<uint32_t> values;
    for (uint32_t at = address;; at += 4) {
        const std::span<const uint8_t> b = program.bytes(at, 4);
        if (b.size() != 4 || (at != address && (found.tables.contains(at) || found.read.contains(at) || found.immediates.contains(at)))) break;
        if (program.executable(at)) {
            bool free = true;
            for (uint32_t n = 0; n < 4; ++n) free = free && found.at(at + n) == Discovery::Unknown;
            if (!free) break;
        }
        const uint32_t v = word(b);
        if (!found.is_code(v)) break;
        values.push_back(v);
    }
    if (values.size() < least) return false;
    found.mark(address, uint32_t(values.size()) * 4, Discovery::Data, Discovery::Data);
    for (const uint32_t v : values) adopt(found, v, Start::Pointer, Evidence::Array, true);
    return true;
}

// The words of the data sections. `rows`: those with another address beside them, in vtables and arrays of handlers; or the others.
void adopt_words(Discovery& found, bool rows, bool late) {
    const Unit& unit = found.unit;
    std::map<uint32_t, uint32_t> tables;                // of jumps, that lie with the data: their entries are places inside functions
    for (const auto& [at, table] : unit.jump_tables) for (const auto& [begin, end] : table.bytes) if (!unit.program.executable(begin)) tables[begin] = end;
    for (const Section& s : unit.program.sections) {
        if (s.execute) continue;
        const auto address_at = [&](size_t at) -> uint32_t {
            if (at + 4 > s.bytes.size()) return 0;
            const uint32_t v = word(std::span<const uint8_t>(s.bytes).subspan(at, 4)), here = s.address + uint32_t(at);
            if (!found.is_code(v)) return 0;
            const auto t = tables.upper_bound(here);
            return t != tables.begin() && here < std::prev(t)->second ? 0 : v;
        };
        uint32_t before = 0;
        for (size_t at = (4 - s.address % 4) % 4; at + 4 <= s.bytes.size(); at += 4) {
            const uint32_t v = address_at(at);
            if (v && rows == (before || address_at(at + 4))) adopt(found, v, Start::Pointer, rows ? Evidence::Array : Evidence::Number, late);
            before = v;
        }
    }
}
}  // namespace

void seed_pointers(Discovery& found) {
    const size_t known = found.starts.size();
    const std::vector<uint32_t> immediates(found.immediates.begin(), found.immediates.end()), arrays(found.arrays.begin(), found.arrays.end()), read(found.read.begin(), found.read.end());
    for (const uint32_t v : immediates) {
        if (v % 4 == 0 && found.at(v) == Discovery::Unknown && adopt_array(found, v, 2)) continue;       // mov dword ptr [ecx], offset vtable
        adopt(found, v, Start::Pointer, Evidence::Immediate, true);
    }
    for (const uint32_t a : arrays) adopt_array(found, a, 1);
    for (const uint32_t a : read) if (a % 4 == 0 && found.at(a) == Discovery::Unknown) adopt_array(found, a, 2);
    adopt_words(found, true, false);
    if (found.starts.size() == known) adopt_words(found, false, false);         // the pass is asked again until it finds nothing: single numbers only when all else is found
}

void seed_late_pointers(Discovery& found) {
    const size_t known = found.starts.size();
    adopt_words(found, true, true);
    if (found.starts.size() == known) adopt_words(found, false, true);
}

void seed_gaps(Discovery& found) {
    for (const Section& s : found.unit.program.sections) {
        if (!s.execute) continue;
        const std::vector<uint8_t>& cover = found.cover.at(&s);
        for (size_t at = 0; at < s.bytes.size(); ++at) {
            const uint8_t b = s.bytes[at];
            if (cover[at] != Discovery::Unknown || b == 0xCC || b == 0x90 || b == 0) continue;
            const uint32_t address = s.address + uint32_t(at);
            // Code that was made to be small is not aligned: there it has to begin as functions do.
            if (address % 16 == 0 || has_a_prologue(std::span<const uint8_t>(s.bytes).subspan(at))) adopt(found, address, Start::Gap, Evidence::Number, true);
        }
    }
}

}  // namespace nue::legacy::x86::tool
