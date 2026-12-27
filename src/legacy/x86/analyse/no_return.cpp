// Functions that do not come back, by what they do: every path from their entry ends in a call or a jump that does not, or in a loop without a way out. What the compiler
// put behind a call of one is not code: padding, a table, or the next function.
#include "analyse/passes.hpp"

namespace nue::legacy::x86::tool {
namespace {
struct Search {
    const Discovery& found;
    Unit& unit;
    std::unordered_map<uint32_t, std::vector<uint32_t>> rests_on;           // function -> those that come back only if it does, as far as was looked
    std::unordered_map<uint32_t, bool> frames;

    bool is_function(uint32_t address) const {
        const auto s = found.starts.find(address);
        return s != found.starts.end() && is_strong(s->second);
    }

    // A function that installs an exception handler may leave through its __except block, which no jump leads to. Compilers let a helper do it (__SEH_prolog).
    static bool installs_handler(const Insn& i) {
        for (unsigned n = 0; n < i.operands(); ++n)
            if (is_memory(i.op[n]) && i.op[n].mem.segment == ZYDIS_REGISTER_FS && (i.op[n].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0) return true;
        return false;
    }
    bool is_prologue(uint32_t function) {
        const auto [known, fresh] = frames.emplace(function, false);
        if (!fresh) return known->second;
        uint32_t address = function;
        for (int n = 0; n < 48; ++n) {
            const Insn i = unit.decoder->at(address);
            if (!i.valid) return false;
            if (installs_handler(i)) return known->second = true;
            const Flow f = unit.flow(i);
            if (f.kind != Flow::Next) return false;
            address = f.next;
        }
        return false;
    }

    bool comes_back(uint32_t function) {
        const auto rests = [&](uint32_t on) { rests_on[on].push_back(function); };
        std::unordered_set<uint32_t> seen;
        std::vector<uint32_t> places{function};
        while (!places.empty()) {
            uint32_t address = places.back();
            places.pop_back();
            bool called = false;
            while (seen.insert(address).second) {
                if (unit.options.host_functions.contains(address)) return !unit.no_return.contains(address);
                if (address != function && is_function(address)) {          // a tail call
                    if (unit.no_return.contains(address)) break;
                    rests(address);
                    return true;
                }
                const Insn i = unit.decoder->at(address);
                if (!i.valid || unit.is_data(address)) {
                    if (called) break;                                      // the end of a path that nothing proves: that call does not come back
                    return true;
                }
                if (installs_handler(i)) return true;
                const Flow f = unit.flow(i);
                switch (f.kind) {
                case Flow::Return: return true;
                case Flow::Stop:                                            // whoever handles the exception may let it go on, except where int3 fills what follows a call
                    if (!called || i.mnemonic() != ZYDIS_MNEMONIC_INT3) return true;
                    break;
                case Flow::Jump: case Flow::Branch: places.push_back(f.target); break;
                case Flow::Call:
                    if (is_prologue(f.target)) return true;
                    if (f.next) rests(f.target);
                    break;
                case Flow::IndirectJump: {
                    if (!f.next) break;                                     // through an import that does not
                    const auto table = unit.jump_tables.find(address);
                    if (table == unit.jump_tables.end()) return true;
                    places.insert(places.end(), table->second.targets.begin(), table->second.targets.end());
                    break;
                }
                case Flow::Next: case Flow::IndirectCall: break;
                }
                if (f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Stop || !f.next) break;
                called = f.kind == Flow::Call || f.kind == Flow::IndirectCall;
                address = f.next;
            }
        }
        return false;
    }
};
}  // namespace

bool find_no_return(const Discovery& found) {
    Search search{found, found.unit, {}, {}};
    std::vector<uint32_t> work;
    for (const auto& [address, start] : found.starts) if (is_strong(start) && start != Start::Entry) work.push_back(address);
    bool more = false;
    while (!work.empty()) {
        const uint32_t function = work.back();
        work.pop_back();
        if (found.unit.no_return.contains(function) || search.comes_back(function)) continue;
        found.unit.no_return.insert(function);
        more = true;
        const auto others = search.rests_on.find(function);
        if (others != search.rests_on.end()) work.insert(work.end(), others->second.begin(), others->second.end());
    }
    return more;
}

}  // namespace nue::legacy::x86::tool
