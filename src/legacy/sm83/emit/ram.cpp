// <name>.ram.cpp: a function for every piece of code in memory, and the table by which the run loop finds them.
#include "emit/ram.hpp"
#include "emit/emit_text.hpp"

namespace nue::legacy::sm83::recomp {
namespace {

std::string array(const std::string& name, const char* what, const std::vector<uint8_t>& bytes) {
    std::string out = "static const uint8_t " + name + "_" + what + "[] = {";
    for (size_t n = 0; n < bytes.size(); ++n) out += (n % 24 == 0 && bytes.size() > 24 ? "\n    " : n ? " " : "") + print("0x%02X,", bytes[n]);
    return out + (bytes.size() > 24 ? "\n};\n" : "};\n");
}

// A line for people: what a piece is and which of its bytes change.
std::string described(const RamPiece& p) {
    std::string out = p.address ? print("  %04X to %04X", p.address, unsigned(p.address) + unsigned(p.bytes.size()) - 1) : std::string("  anywhere    ");
    out += print("  %zu instructions", p.code.size());
    std::string changes;
    for (const auto& [n, i] : p.code) for (size_t k = 1; k < i.length; ++k) if (!p.mask[n + k]) changes += print(" %04X", unsigned(p.address + n + k));
    if (p.address && !changes.empty()) out += ", operands that change:" + changes;
    if (p.wram_bank) out += print(", bank %u", p.wram_bank);
    if (!p.from.empty()) out += ", a transfer to object memory, from " + p.from;
    return out + "\n";
}

}  // namespace

RamFile ram_file(const Config& config, const Analysis& analysis, const std::string& start) {
    RamFile file{start, 0};
    std::vector<RamPiece> pieces = transfer_pieces(config.rom);
    const size_t anywhere = pieces.size();
    std::set<uint16_t> across;
    for (RamPiece& p : ram_pieces(config, analysis, &across)) pieces.push_back(std::move(p));

    if (!pieces.empty()) file.report = print("\nCode in memory: %zu blocks given, %zu translated\n", config.ram_code.size(), pieces.size());
    else if (!config.ram_code.empty()) file.report = print("\nCode in memory: %zu blocks given, none of them has instructions that can be translated\n", config.ram_code.size());
    for (const RamPiece& p : pieces) if (p.address || !p.from.empty()) file.report += described(p);            // the parts of a transfer routine go without saying
    for (uint16_t a : across) file.report += print("  %04X  lies across two kinds of memory: left to the interpreter\n", a);
    if (pieces.empty()) return file;

    const std::string table = config.prefix + "ram_blocks";
    std::string functions, rows;
    std::set<std::string> names;
    for (size_t n = 0; n < pieces.size(); ++n) {
        const RamPiece& p = pieces[n];
        const std::string first = config.prefix + (n < anywhere ? print("sm83_anywhere_%zu", n + 1) : print("sm83_ram_%04X", p.address));
        std::string name = first;
        for (unsigned version = 2; !names.insert(name).second; ++version) name = first + print("_%u", version);
        std::vector<uint8_t> entries(p.bytes.size());
        for (const auto& [at, i] : p.code) entries[at] = 1;
        functions += "\n" + ram_function(p, name, table + print("[%zu]", n));
        functions += array(name, "bytes", p.bytes) + array(name, "mask", p.mask);
        if (p.address) functions += array(name, "entries", entries);
        rows += print("    {0x%04X, %zu, ", p.address, p.bytes.size()) + name + "_bytes, " + name + "_mask, " + print("%u, ", p.wram_bank) + name + ", " + (p.address ? name + "_entries" : std::string("nullptr")) + "},\n";
    }
    file.blocks = unsigned(pieces.size());
    file.text += "\nextern const RamBlock " + table + "[];\n" + functions + "\nconst RamBlock " + table + "[] = {\n" + rows + "};\n";
    return file;
}

}  // namespace nue::legacy::sm83::recomp
