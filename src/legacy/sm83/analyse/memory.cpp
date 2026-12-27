#include "analyse/memory.hpp"

namespace nue::legacy::sm83::recomp {

static void follow(const RamCode& code, Walk& walk, Problems& problems) {
    std::set<size_t> seen;
    std::vector<size_t> open{0};
    while (!open.empty()) {
        size_t n = open.back();
        open.pop_back();
        while (n < code.bytes.size() && seen.insert(n).second) {
            uint8_t bytes[3] = {};
            for (size_t k = 0; k < 3 && n + k < code.bytes.size(); ++k) bytes[k] = code.bytes[n + k];
            const uint16_t address = uint16_t(code.address + n);
            const isa::Instruction i = isa::decode(address, bytes);
            if (!(i.flags & isa::kExists)) {
                if (n == 0) problems.add(at(0, address), "a block of code in memory that begins with no instruction");
                break;
            }
            if (n + i.length > code.bytes.size()) break;
            const bool conditional = (i.flags & isa::kConditional) != 0;
            bool changes = false;                                  // the program writes the operand: it is another one when it runs
            for (unsigned k = 1; k < i.length; ++k) changes = changes || code.changes.count(uint16_t(n + k)) != 0;
            if ((i.flags & (isa::kJump | isa::kCall)) && !(i.flags & isa::kIndirect) && !changes) {
                const uint16_t to = i.target();
                if (to >= code.address && size_t(to - code.address) < code.bytes.size()) open.push_back(size_t(to - code.address));
                else if (sensible(to) && to < 0x4000) walk.begin(at(0, to), Found::configured, Level::firm, walk.nothing_known(at(0, to)));         // at 4000 there could be any bank
            }
            if (!conditional && (i.flags & (isa::kJump | isa::kReturn))) break;
            n += i.length;
        }
    }
}

void follow_memory(const Config& config, Walk& walk, Problems& problems) {
    for (const RamCode& code : config.ram_code) if (!code.bytes.empty()) follow(code, walk, problems);
}

}  // namespace nue::legacy::sm83::recomp
