// What the tests of translated code share: a cartridge that knows which accesses are the reading of instructions, comparison of two machines, and files for the makers of guests.
#pragma once

#include "cartridge.hpp"
#include "isa/isa.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace nue::legacy::sm83::test {

struct Access {
    uint64_t at;                                                   // c.now when it began
    uint8_t kind;                                                  // 1 read, 2 write
    uint16_t address;
    uint8_t value;
    friend bool operator==(const Access&, const Access&) = default;
};

// Translated code does everything that the processor does on the bus but read its own bytes. This cartridge writes down all accesses but those: the first ones of every instruction that the interpreter runs, as many
// as the instruction has bytes. Two of them, one with a program and one without, have the same list.
class Recorder : public Cartridge {
public:
    explicit Recorder(std::vector<uint8_t> rom) : Cartridge(std::move(rom)), read_(c.bus.read), write_(c.bus.write) {
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { Recorder& m = of(x); const uint8_t v = m.read_(x, a); if (x.now >= m.fetched_) m.accesses.push_back({x.now, 1, a, v}); return v; };
        c.bus.write = [](Context& x, uint16_t a, uint8_t v) { Recorder& m = of(x); m.accesses.push_back({x.now, 2, a, v}); m.write_(x, a, v); };
        interpreter_.interpreting = [](void* user, const Context& x) { Recorder& m = *static_cast<Recorder*>(user); ++m.interpreted; m.expect_fetch(x); };
        interpreter_.user = this;
        c.observer = &interpreter_;
    }
    std::vector<Access> accesses;
    // sm83::step is about to run the instruction at c.pc. The loop says so by the observer; a test that calls step itself says it here.
    void expect_fetch(const Context& x) {
        const uint8_t bytes[3] = {peek(x, x.pc), peek(x, uint16_t(x.pc + 1)), 0};
        fetched_ = x.now + uint64_t(isa::decode(x.pc, bytes).length) * x.mcycle;
    }
    void forget() { accesses.clear(); fetched_ = 0; }

private:
    static Recorder& of(Context& x) { return static_cast<Recorder&>(*static_cast<Cartridge*>(x.bus.user)); }
    uint8_t (*read_)(Context&, uint16_t);
    void (*write_)(Context&, uint16_t, uint8_t);
    Observer interpreter_;
    uint64_t fetched_ = 0;                                         // reads before this time are bytes of an instruction
};

// The first field that differs, or null. Everything that the processor remembers is in it.
inline const char* difference(const Context& x, const Context& y) {
    if (ops::af(x) != ops::af(y)) return x.a != y.a ? "a" : "f";
    if (bc(x) != bc(y)) return "bc";
    if (de(x) != de(y)) return "de";
    if (hl(x) != hl(y)) return "hl";
    if (x.sp != y.sp) return "sp";
    if (x.pc != y.pc) return "pc";
    if (x.now != y.now) return "now";
    if (x.ime != y.ime || x.ei_delay != y.ei_delay) return "ime";
    if (x.halted != y.halted || x.stopped != y.stopped || x.halt_bug != y.halt_bug || x.locked != y.locked) return "halted";
    if (x.ie != y.ie) return "ie";
    if (x.iflag != y.iflag) return "iflag";
    if (x.rom_bank[0] != y.rom_bank[0] || x.rom_bank[1] != y.rom_bank[1]) return "rom_bank";
    return nullptr;
}

// Says where two lists of accesses part.
inline void print_difference(const std::vector<Access>& one, const std::vector<Access>& other) {
    size_t n = 0;
    while (n < one.size() && n < other.size() && one[n] == other[n]) ++n;
    for (const auto* list : {&one, &other}) {
        if (n < list->size()) std::printf("    access %zu at %llu: %s %04X %02X\n", n, static_cast<unsigned long long>((*list)[n].at), (*list)[n].kind == 1 ? "read" : "write", (*list)[n].address, (*list)[n].value);
        else std::printf("    access %zu: none\n", n);
    }
}

// The same numbers on every machine.
struct Random {
    uint32_t state;
    uint32_t operator()(uint32_t below) { state = state * 1664525u + 1013904223u; return uint32_t((uint64_t(state >> 8) * below) >> 24); }
};

inline bool write_bytes(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    f.close();
    return !f.fail();
}
inline bool write_text(const std::string& path, const std::string& text) { return write_bytes(path, std::vector<uint8_t>(text.begin(), text.end())); }
inline std::vector<uint8_t> read_bytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
// The beginning of a configuration: `<name>.gb` beside it, output in `generated`, names with the guest's own in front, so that many of them fit into one program.
inline std::string configuration(const std::string& name, const std::vector<uint8_t>& rom) {
    char hash[24];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(rom_hash(rom.data(), rom.size())));
    return "[main]\nrom = \"" + name + ".gb\"\nrom_hash = \"" + hash + "\"\noutput = \"generated\"\nname = \"" + name + "\"\nprefix = \"" + name + "_\"\n";
}
inline std::string entry(unsigned bank, unsigned address, const char* name = nullptr) {
    char text[80];
    std::snprintf(text, sizeof text, "\n[[entry]]\nbank = %u\naddress = 0x%04X\n", bank, address);
    return std::string(text) + (name ? "name = \"" + std::string(name) + "\"\n" : std::string());
}

}  // namespace nue::legacy::sm83::test
