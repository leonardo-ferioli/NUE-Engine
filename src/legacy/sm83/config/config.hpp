// The configuration of nue_sm83_recomp, a TOML file. Relative paths are relative to that file. Names are the ones of the other recompilers of NUE where they mean the same.
//
//   [main]
//   rom = "game.gb"
//   rom_hash = "0123456789abcdef"         optional: refuse any other file (rom_hash, program.hpp)
//   output = "generated"                  folder
//   name = "game"                         files: <name>.h, <name>.bank_NNN.cpp ..., <name>.ram.cpp, <name>.program.cpp, <name>.report.txt
//   prefix = ""                           put before every symbol: `extern const Program <prefix>program`
//   symbols = "game.sym"                  optional, the format of RGBDS and the emulators: "BB:AAAA Name", ";" begins a comment
//   traces = ["a.trace"]                  optional: what the interpreter had to run (trace.hpp); "BB:AAAA" for ROM, "ram AAAA xx ?? xx" for code in memory
//   analysis = "analysis.toml"            optional: writes what was found, in the form that this file takes
//   allow_unresolved = false              true: an entry given here that does not decode is a warning
//
//   [[entry]]                             code begins here. window: 0 or 1, by default the one that the address says; name: optional
//   bank = 1
//   address = 0x4A20
//   name = "main_loop"
//   [[data]]                              bytes that are never decoded: bank, address, size
//   [[jump_table]]                        16-bit addresses: bank, address, entries; target_bank when they are in another one
//   [[inline_arguments]]                  a routine that goes back `bytes` past its CALL: bank, address, bytes
//   [[ram_code]]                          these bytes of the ROM run at this address of memory: address, size, rom_bank, rom_address; changes = [1, 5]: offsets of operands that the program writes
//   [[hook]]                              the port's own function runs instead: bank, address, function
//
// `address` is always the processor's, 0000 to 7FFF, and `bank` goes without saying only at 0000: bank 0. A key that is not in this list, a number that cannot be one of these or a name that C++ does not take is
// an error of the file: what it was meant to say would be missing without a word.
//
// What is guessed and does not decode is dropped; what is written here and does not decode is an error. A `JP HL`, or a call into a bank that nobody can know, is neither: the run loop finds it when it runs.
#pragma once

#include <cstdint>
#include <compare>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::sm83::recomp {

// A place in the ROM as the processor sees it: which bank, shown in which window. The same bank in the other window is other code.
struct Location {
    uint8_t window = 0;                        // 0: 0000-3FFF, 1: 4000-7FFF
    uint16_t bank = 0;
    uint16_t address = 0;                      // of the processor
    friend auto operator<=>(const Location&, const Location&) = default;
    size_t offset() const { return size_t(bank) * 0x4000 + (address & 0x3FFF); }               // in the file
};
inline Location at(uint16_t bank, uint16_t address) { return {uint8_t(address >> 14 & 1), bank, address}; }

// Who says that code begins there. A symbol file names data as well, so a symbol that does not decode is no error; what stands in the configuration or was run (a trace) is code.
enum class EntryFrom : uint8_t { configured, symbol, trace };

struct Entry { Location where; std::string name; EntryFrom from = EntryFrom::configured; };
struct Data { Location where; uint32_t size = 0; };
struct Table { Location where; unsigned entries = 0; int target_bank = -1; };                  // -1: the bank of the table, or bank 0 for addresses there
struct InlineArguments { Location routine; unsigned bytes = 0; };
struct RamCode { uint16_t address = 0; std::vector<uint8_t> bytes; std::set<uint16_t> changes; uint16_t wram_bank = 0; };
struct Hook { Location where; std::string function; };

struct Config {
    std::string rom_path, rom_hash, output = "generated", name = "game", prefix, symbols, analysis;
    std::vector<std::string> traces;
    bool allow_unresolved = false;
    std::vector<Entry> entries;                // with the ones of `symbols` and `traces`
    std::vector<Data> data;
    std::vector<Table> tables;
    std::vector<InlineArguments> inline_arguments;
    std::vector<RamCode> ram_code;             // with the ones of `traces`
    std::vector<Hook> hooks;
    std::vector<uint8_t> rom;                  // the file, filled up with FF to a power of two of at least 32 KiB: what a cartridge has, and what gb/loader makes of the same file
};

// Reads the file and everything it names. False with a message.
bool read_config(const std::string& path, Config* out, std::string* error);

// Adds the symbols of ROM in a symbol file to `out` (config_symbols.cpp). False when it cannot be opened.
bool read_symbols(const std::string& path, std::vector<Entry>* out);

// What goes wrong while a ROM is translated. The tool prints them all, then fails.
struct Problem { Location where; std::string text; };
class Problems {
public:
    void add(Location where, std::string text) { list_.push_back({where, std::move(text)}); }
    const std::vector<Problem>& list() const { return list_; }
private:
    std::vector<Problem> list_;
};

}  // namespace nue::legacy::sm83::recomp
