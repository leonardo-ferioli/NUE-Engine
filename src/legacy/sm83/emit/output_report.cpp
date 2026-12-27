// <name>.report.txt: how much code was found and how, and every place that is left to the run loop, with what to write into the configuration if a trace shows that something went to the interpreter from there.
// None of it is an error: the loop finds at run time what nobody could know before.
#include "emit/emit_text.hpp"
#include "emit/files.hpp"
#include "emit/output.hpp"
#include "nue_legacy/sm83/program.hpp"

#include <vector>

namespace nue::legacy::sm83::recomp {
namespace {

const char* found_name(Found found) {
    switch (found) {
        case Found::entry: return "from 0100 and the interrupts";
        case Found::configured: return "from the configuration";
        case Found::symbol: return "from the symbol file";
        case Found::trace: return "from a trace";
        case Found::jump: return "a jump";
        case Found::call: return "a call";
        case Found::far_call: return "a call into another bank";
        case Found::table: return "a table";
        case Found::inline_arguments: return "past the arguments of a call";
        case Found::pointer: return "an address in memory or on the stack";
        case Found::count: break;
    }
    return "?";
}

std::string numbers(uint16_t bank, uint16_t address) { return print("bank = 0x%02X, address = 0x%04X", bank, address); }

// What would settle a place, in the words of the configuration.
std::string settle(const Analysis& analysis, const Location& where) {
    const auto found = analysis.code.find(where);
    if (found == analysis.code.end()) return "[[entry]] " + numbers(where.bank, where.address) + ", if there is code";
    const isa::Instruction& i = found->second.instruction;
    if (i.flags & isa::kIndirect) return "[[jump_table]] with bank, address and entries, if it reads its target from a table; else an [[entry]] for each place it goes to";
    if (i.flags & isa::kReturn) return "[[entry]] for the place that the stack holds then";
    if (i.flags & (isa::kJump | isa::kCall)) {
        const uint16_t to = i.target();
        if (to >= 0x8000) return print("[[ram_code]] address = 0x%04X, with size, rom_bank and rom_address of the bytes that are copied there", to);
        if (to >> 14 != where.window) return print("[[entry]] address = 0x%04X, with the bank that is shown then", to);
        return "[[entry]] " + numbers(where.bank, to);
    }
    return print("[[entry]] address = 0x%04X, with the bank that is shown then", i.next());
}

struct Bank { unsigned instructions = 0, functions = 0, bytes = 0; };

}  // namespace

std::string report_text(const Output& o, const RamFile& ram) {
    const Config& config = o.config;
    const Analysis& analysis = o.analysis;
    std::string out = std::string(kWritten) + "\n";
    out += print("ROM: %zu bytes, hash %016llx\n", config.rom.size(), static_cast<unsigned long long>(rom_hash(config.rom.data(), config.rom.size())));

    std::map<std::pair<unsigned, unsigned>, Bank> banks;           // (bank, window)
    size_t instructions = 0;
    for (const Run& r : o.runs) {
        Bank& b = banks[{r.begin().bank, r.begin().window}];
        unsigned end = 0;                                          // bytes that two decodings share count once
        for (const Location& l : r.code) {
            const unsigned from = l.address, to = from + analysis.code.at(l).instruction.length;
            if (to > end) b.bytes += to - (from > end ? from : end);
            end = to > end ? to : end;
        }
        b.instructions += unsigned(r.code.size());
        ++b.functions;
        instructions += r.code.size();
    }
    out += print("Translated: %zu instructions in %zu functions\n", instructions, o.runs.size());
    for (const auto& [place, b] : banks) {
        out += print("  bank %02X at %04X: %u instructions, %u bytes, %u functions\n", place.first, place.second * 0x4000, b.instructions, b.bytes, b.functions);
    }

    size_t how[size_t(Found::count)] = {};
    std::vector<Location> left;                                    // decoded and not translated
    for (const auto& [where, site] : analysis.code) {
        if (site.found < Found::count) ++how[size_t(site.found)];
        if (!translated(where, site.instruction)) left.push_back(where);
    }
    out += "\nHow the instructions were found, by the first way that reached them\n";
    for (size_t f = 0; f < size_t(Found::count); ++f) if (how[f]) out += print("  %-40s %zu\n", found_name(Found(f)), how[f]);

    if (!analysis.tables.empty()) out += print("\nTables of addresses: %zu\n", analysis.tables.size());
    for (const TableFound& t : analysis.tables) out += print("  %02X:%04X  %u entries\n", t.where.bank, t.where.address, t.entries);
    if (!config.hooks.empty()) out += "\nHooks\n";
    for (const Hook& h : config.hooks) out += print("  %02X:%04X  ", h.where.bank, h.where.address) + h.function + "\n";
    if (!config.ram_code.empty()) out += print("\nCode in memory: %zu blocks given, %u translated; the others are interpreted\n", config.ram_code.size(), ram.blocks);
    if (!left.empty()) out += "\nLeft to the interpreter: their bytes go on in the other window, where another bank can be, or are no instruction\n";
    for (const Location& l : left) out += print("  %02X:%04X  ", l.bank, l.address) + analysis.code.at(l).instruction.text() + "\n";

    out += print("\nLeft to the run loop: %zu places\n", analysis.unresolved.size());
    for (const Unresolved& u : analysis.unresolved) {
        const auto found = analysis.code.find(u.where);
        out += print("  %02X:%04X  ", u.where.bank, u.where.address) + (found == analysis.code.end() ? std::string("not decoded") : found->second.instruction.text()) + ": " + comment(u.why) + "\n";
        out += "            " + settle(analysis, u.where) + "\n";
    }
    return out;
}

}  // namespace nue::legacy::sm83::recomp
