// Programs of the size of a game. One is made by chance as programs are made: 1,500 routines in 24 banks that call each other in every way that the analysis knows, with data between them, and the test knows each
// instruction. The others are noise: the analysis has to come to an end with something that holds together, whatever the bytes are.
#include "analyse_support.hpp"
#include "emit_support.hpp"

#include <chrono>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

class Game {
public:
    static constexpr unsigned kBanks = 32, kRoutines = 1500;
    Game() : rom(size_t(kBanks) * 0x4000, 0xFF), at_(kBanks, 0x4000) {
        rom[0x147] = 0x19;
        at_[0] = 0x0200;
        library();
        // Each is called by one that comes later, so all of them are reached from the last.
        std::vector<std::vector<unsigned>> called(kRoutines);
        for (unsigned n = 0; n + 1 < kRoutines; ++n) called[std::min(kRoutines - 1, n + 1 + random_(40))].push_back(n);
        for (unsigned n = 0; n < kRoutines; ++n) routine(called[n]);
        // 0100: JP 0150; there the last one is called.
        begin(at(0, 0x0100));
        op3(0xC3, 0x0150);
        begin(at(0, 0x0150));
        op3(0x31, 0xDFFF);
        call(places_.back());
        op2(0x18, 0xFE);
    }
    std::vector<uint8_t> rom;
    std::set<Location> code;
    unsigned tables = 0;

private:
    void begin(const Location& where) { here_ = where; }
    void byte(unsigned v) { rom[here_.offset()] = uint8_t(v); ++here_.address; }
    void op(unsigned a) { code.insert(here_); byte(a); }
    void op2(unsigned a, unsigned b) { op(a); byte(b); }
    void op3(unsigned a, unsigned n) { op(a); byte(n); byte(n >> 8); }

    // The routines of bank 0 that the others use. FF90 has the number of the present bank.
    void library() {
        begin(at(0, 0x0028));                                      // RST 28: the table behind it, by A
        op(0x87); op(0xE1); op(0x5F); op2(0x16, 0x00); op(0x19); op(0x2A); op(0x66); op(0x6F); op(0xE9);
        begin(at(0, at_[0]));
        through_ = here_.address;                                  // JP HL
        op(0xE9);
        far_ = here_.address;                                      // the bank in B, the address in HL
        op2(0xF0, 0x90); op(0xF5); op(0x78); op2(0xE0, 0x90); op3(0xEA, 0x2000); op3(0xCD, through_); op(0xF1); op2(0xE0, 0x90); op3(0xEA, 0x2000); op(0xC9);
        behind_ = here_.address;                                   // address and bank behind the CALL
        op(0xE1); op(0x2A); op(0x5F); op(0x2A); op(0x57); op(0x2A); op(0xE5); op(0x47); op(0x62); op(0x6B); op3(0xC3, far_);
        at_[0] = here_.address;
    }

    void routine(const std::vector<unsigned>& calls) {
        const unsigned bank = random_(12) ? 1 + random_(24) : 0;
        begin(at(uint16_t(bank), uint16_t(at_[bank])));
        places_.push_back(here_);
        std::vector<unsigned> behind;                              // for a table at the end: whoever is in the same bank or in bank 0
        for (unsigned n : calls) {
            body();
            const Location& to = places_[n];
            if (direct(to) && random_(3)) behind.push_back(n);
            else call(to);
        }
        body();
        if (behind.empty()) op(0xC9);
        else {
            op2(0xF0, 0xA0);
            op(0xEF);
            for (unsigned n : behind) { byte(places_[n].address); byte(places_[n].address >> 8); }
            byte(0xFF);
            byte(0xFF);
            ++tables;
        }
        for (unsigned n = random_(12); n; --n) byte(random_(256));
        at_[bank] = here_.address;
        CHECK(here_.address < (bank ? 0x7E00 : 0x3E00));
    }

    bool direct(const Location& to) const { return to.window == 0 || (here_.window == 1 && here_.bank == to.bank); }
    void call(const Location& to) {
        const unsigned way = direct(to) ? 0 : 1 + random_(here_.window == 0 ? 3 : 2);
        if (way == 0) op3(0xCD, to.address);
        else if (way == 1) {                                       // by registers, in either order
            const bool first = random_(2) != 0;
            if (first) op2(0x06, to.bank);
            op3(0x21, to.address);
            if (!first) op2(0x06, to.bank);
            op3(0xCD, far_);
        } else if (way == 2) {
            op3(0xCD, behind_);
            byte(to.address);
            byte(to.address >> 8);
            byte(to.bank);
        } else {                                                   // by itself, and the bank is put back
            op2(0x3E, to.bank);
            op3(0xEA, 0x2000);
            op3(0xCD, to.address);
            op2(0xF0, 0x90);
            op3(0xEA, 0x2000);
        }
    }

    // Some instructions that change registers and memory, with a loop or a condition around a few of them.
    void body() {
        for (unsigned n = random_(4); n; --n) {
            const unsigned kind = random_(5);
            if (kind == 0) {                                       // a loop
                op2(0x0E, 1 + random_(20));
                const unsigned back = here_.address;
                few(false);
                op(0x0D);
                op2(0x20, back - (here_.address + 2));
            } else if (kind == 1) {                                // over the next ones
                op2(0xFE, random_(256));
                const Location jump = here_;
                op2(0x20 | random_(4) << 3, 0);
                few(true);
                rom[jump.offset() + 1] = uint8_t(here_.address - jump.address - 2);
            } else if (kind == 2) {
                op(0xC5);
                few(true);
                op(0xC1);
            } else few(true);
        }
    }
    void few(bool c) {
        for (unsigned n = 1 + random_(4); n; --n) switch (random_(9)) {
            case 0: op(0x80 | random_(64)); break;                 // on A
            case 1: op2(c ? 0x0E : 0x16, random_(256)); break;     // LD C, LD D
            case 2: op3(0x11, random_(0x10000)); break;
            case 3: op3(0xEA, 0xC000 + random_(0x1000)); break;
            case 4: op3(0xFA, 0xC000 + random_(0x1000)); break;
            case 5: op2(0xE0, 0xA0 + random_(0x40)); break;
            case 6: op(0x13); break;
            case 7: { code.insert(here_); byte(0xCB); byte(0x10 | random_(8) << 3 | 2); break; }          // on D
            default: { const unsigned which = random_(8); op2(0xC6 | which << 3, random_(256)); break; }
        }
    }

    Random random_{1989};
    Location here_;
    std::vector<unsigned> at_;                                     // where the next routine of a bank begins
    std::vector<Location> places_;
    uint16_t through_ = 0, far_ = 0, behind_ = 0;
};

static double seconds(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count(); }

TEST_CASE(program) {
    const Game p;
    Config config;
    config.rom = p.rom;
    Problems problems;
    const auto start = std::chrono::steady_clock::now();
    const Analysis a = analyse(config, problems);
    std::printf("  %zu instructions, %u tables, %.2f s\n", a.code.size(), p.tables, seconds(start));
    CHECK(p.code.size() > 15000 && p.tables > 50);
    unsigned missing = 0, more = 0;
    for (const Location& l : p.code) if (!a.code.count(l) && ++missing <= 10) std::printf("  not found: %02X:%04X\n", l.bank, l.address);
    for (const auto& [l, site] : a.code) if (!p.code.count(l) && ++more <= 10) std::printf("  no code: %02X:%04X %s\n", l.bank, l.address, site.instruction.text().c_str());
    CHECK_EQ(missing, 0u);
    CHECK_EQ(more, 0u);
    CHECK_EQ(a.tables.size(), size_t(p.tables));
    CHECK(problems.list().empty());
    for (const Unresolved& u : a.unresolved) std::printf("  open: %02X:%04X %s\n", u.where.bank, u.where.address, u.why.c_str());
    CHECK(a.unresolved.empty());
}

// Whatever is said about a ROM has to agree with itself: instructions that exist and are what the bytes say, and every place that control goes to for sure is code as well, or the instruction is reported.
static bool holds_together(const Config& config, const Analysis& a) {
    std::set<Location> open;
    for (const Unresolved& u : a.unresolved) {
        if (!a.code.count(u.where)) return false;
        open.insert(u.where);
    }
    for (const auto& [l, site] : a.code) {
        const isa::Instruction& i = site.instruction;
        if (l.offset() >= config.rom.size() || i.address != l.address || !(i.flags & isa::kExists)) return false;
        if (config.rom[l.offset()] != (i.opcode & 0x100 ? 0xCB : i.opcode)) return false;
        const bool across = (unsigned(l.address) + i.length - 1) >> 14 != l.window;
        if (across || open.count(l)) continue;
        // A write can put another bank in the place of the one that it runs from.
        const bool goes_on = !(i.flags & isa::kWrites) && !(i.flags & (isa::kCall | isa::kIndirect)) && ((i.flags & isa::kConditional) || !(i.flags & (isa::kJump | isa::kReturn)));
        if (goes_on && i.next() >> 14 == l.window && !a.code.count({l.window, l.bank, i.next()})) { std::printf("  %02X:%04X goes on into nothing\n", l.bank, l.address); return false; }
        if ((i.flags & (isa::kJump | isa::kCall)) && !(i.flags & isa::kIndirect) && i.target() >> 14 == l.window && !a.code.count({l.window, l.bank, i.target()})) {
            std::printf("  %02X:%04X goes to nothing\n", l.bank, l.address);
            return false;
        }
    }
    for (const Location& l : a.entries) if (!a.code.count(l)) return false;
    return true;
}

TEST_CASE(noise) {
    const uint8_t types[] = {0x00, 0x01, 0x06, 0x13, 0x19, 0xFF};
    double longest = 0;
    size_t most = 0;
    for (uint32_t seed = 1; seed <= 60; ++seed) {
        Random random{seed};
        Config config;
        config.rom.resize(size_t(0x8000) << random(5));
        // Bytes of one kind for a while, then of another: anything, or opcodes that are met in programs.
        for (size_t n = 0; n < config.rom.size();) {
            const unsigned kind = random(4);
            for (unsigned k = 40 + random(400); k && n < config.rom.size(); --k) {
                static const uint8_t common[] = {0x21, 0xCD, 0xC9, 0x20, 0x28, 0x18, 0x2A, 0x66, 0x6F, 0xE9, 0xE5, 0xD5, 0xE1, 0x19, 0xEA, 0x3E, 0xC3, 0xEF, 0xFE, 0x87, 0x5F, 0x40, 0x41, 0x01, 0x02};
                config.rom[n++] = kind == 0 ? uint8_t(random(256)) : common[random(sizeof common)];
            }
        }
        config.rom[0x147] = types[seed % sizeof types];
        for (unsigned n = 0; n < 200; ++n) {
            const uint16_t bank = uint16_t(random(uint32_t(config.rom.size() / 0x4000))), address = uint16_t(random(0x8000));          // one after the other: compilers do not agree on the order of arguments
            config.entries.push_back({at(bank, address), "", n % 2 ? EntryFrom::symbol : EntryFrom::trace});
        }
        Problems problems, again;
        const auto start = std::chrono::steady_clock::now();
        const Analysis a = analyse(config, problems);
        longest = std::max(longest, seconds(start));
        most = std::max(most, a.code.size());
        const bool good = holds_together(config, a);
        CHECK(good);
        if (!good) std::printf("  seed %u\n", unsigned(seed));
        if (seed > 10) continue;
        const Analysis b = analyse(config, again);                 // the same again, in the same order
        CHECK(b.code.size() == a.code.size() && b.tables.size() == a.tables.size() && b.unresolved.size() == a.unresolved.size() && again.list().size() == problems.list().size());
    }
    std::printf("  at most %zu instructions and %.2f s\n", most, longest);
}

TEST_MAIN_BEGIN
RUN(program);
RUN(noise);
TEST_MAIN_END
