// Guests with every instruction that the recompiler translates, for the comparison with the interpreter (test_every_<processor>.cpp). The other guests were written by hand: each instruction does its work there, with the
// registers that a person takes for it. Here each one has registers and numbers at random, among them the same register several times and $0, and between others at random, so that what one instruction leaves for the
// next (a load on its way, a prefix, a flag, the accumulator) meets instructions that nobody thought of together.
//
// The words are those of translator.hpp for which the recompiler has a translation, without jumps and branches, which would lead anywhere, without eret, which ends a function, and without the ones that write ra, where
// the way back is. For each instruction kEach words are kept. They are the same in every build: the numbers come from a counter.
#pragma once

#include "mips/asm/assembler.hpp"
#include "translator.hpp"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace nue::legacy::mips::test {

class Shuffler {
public:
    uint32_t next() {                                                    // splitmix64
        state_ += 0x9E3779B97F4A7C15ull;
        uint64_t v = state_;
        v = (v ^ v >> 30) * 0xBF58476D1CE4E5B9ull;
        v = (v ^ v >> 27) * 0x94D049BB133111EBull;
        return uint32_t(v ^ v >> 31);
    }
    uint32_t below(uint32_t n) { return next() % n; }
private:
    uint64_t state_ = 1;
};

// A load or store by its opcode: its lower half is a distance, which has to stay small for the address to stay in the window of the test. Those of the PSP's vector unit keep the two lowest bits for something else.
inline bool reaches_memory(Profile profile, uint32_t op) {
    if (op >= 0x20 && op <= 0x2E) return true;                                                    // and cache (0x2F) as it comes: it reaches nothing
    if (profile != Profile::r3000a && profile != Profile::iop && (op == 0x30 || op == 0x31 || op == 0x38 || op == 0x39)) return true;
    switch (profile) {
    case Profile::r3000a: return op == 0x32 || op == 0x3A;
    case Profile::vr4300: return op == 0x1A || op == 0x1B || op == 0x34 || op == 0x35 || op == 0x37 || op == 0x3C || op == 0x3D || op == 0x3F;
    case Profile::r5900: return op == 0x1A || op == 0x1B || op == 0x1E || op == 0x1F || op == 0x36 || op == 0x37 || op == 0x3E || op == 0x3F;
    case Profile::allegrex: return op == 0x32 || op == 0x35 || op == 0x36 || op == 0x3A || op == 0x3D || op == 0x3E;
    default: return false;
    }
}

// sc and scd leave in rt whether they stored; the decoder does not name rt among the registers that they write.
inline bool conditional(Profile profile, uint32_t op) { return (op == 0x38 && (profile == Profile::vr4300 || profile == Profile::allegrex)) || (op == 0x3C && profile == Profile::vr4300); }

inline int make_every(const std::string& folder, const std::string& name, Profile profile, const std::string& settings) {
    constexpr size_t kEach = 8, kTogether = 6, kMemory = 2;              // words of each instruction; instructions in a function; of these, how many may reach memory: each has to meet a pointer
    Translator translator(profile);
    Shuffler random;
    struct Kept { std::vector<uint32_t> words; uint32_t seen = 0; };
    std::map<RabbitizerInstrId, Kept> all;
    every_word([&] { return random.next(); }, [&](uint32_t word) {
        recomp::Instruction i = translator.decode(word);
        if (!i.valid) i = translator.decode(word = translator.plain(word));
        if (!i.valid || i.nop() || i.transfers() || i.id == RABBITIZER_INSTR_ID_cpu_eret || i.writes() >> 31 || !translator.translates(i)) return;
        if (conditional(profile, i.op()) && i.rt() == 31) return;
        Kept& kept = all[i.id];
        ++kept.seen;                                                     // each word that there is has the same chance to be among the kEach
        if (kept.words.size() < kEach) kept.words.push_back(word);
        else if (const uint32_t place = random.below(kept.seen); place < kEach) kept.words[place] = word;
    });
    if (all.size() < 40) { std::fprintf(stderr, "only %zu instructions\n", all.size()); return 1; }

    std::vector<uint32_t> words;
    for (auto& [id, kept] : all) {
        // One of them with the same register in all three places of a word of the usual form, if that is still the same instruction
        const uint32_t reg = 1 + random.below(25), same = (kept.words[0] & 0xFC0007FFu) | reg << 21 | reg << 16 | reg << 11;
        if (const recomp::Instruction i = translator.decode(same); i.valid && i.id == id && translator.translates(i)) kept.words[0] = same;
        words.insert(words.end(), kept.words.begin(), kept.words.end());
    }
    for (uint32_t& word : words) {
        if (!reaches_memory(profile, word >> 26)) continue;
        if ((word >> 21 & 31) == 31) word &= ~(3u << 21);                 // ra is no pointer: gp instead
        const uint32_t distance = word >> 21 & 31 ? random.below(0x80) - 0x40u : random.below(0x40);         // from $0 the window begins at 0
        const uint32_t low = word >> 26 >= 0x32 && profile == Profile::allegrex ? word & 3u : distance & 3u;
        const uint32_t changed = (word & 0xFFFF0000u) | (distance & 0xFFFCu) | low;
        const recomp::Instruction before = translator.decode(word), after = translator.decode(changed);
        if (after.valid && after.id == before.id && translator.translates(after)) word = changed;
    }
    for (size_t k = words.size(); k > 1; --k) std::swap(words[k - 1], words[random.below(uint32_t(k))]);

    Assembler a(0x00010000, big_endian(profile));
    std::vector<uint32_t> later;                                         // reach memory, and wait for a function with room for them
    size_t next = 0;
    for (unsigned n = 0; next < words.size() || !later.empty(); ++n) {
        char symbol[32];
        std::snprintf(symbol, sizeof symbol, "mix_%u", n);
        a.function(symbol);
        size_t together = 0, memory = 0;
        uint32_t written = 0;                                            // registers that something before has written: they are no pointers any more
        const auto put = [&](uint32_t word) {                            // false: it does not fit here
            const recomp::Instruction i = translator.decode(word);
            if (reaches_memory(profile, i.op())) {
                if (memory == kMemory || (written >> i.rs() & 1)) return false;
                ++memory;
            }
            written |= i.writes() | (conditional(profile, i.op()) ? 1u << i.rt() : 0) | (i.id == RABBITIZER_INSTR_ID_cpu_syscall ? 1u << 2 : 0);       // the test's host answers a system call in v0
            a.word(word);
            ++together;
            return true;
        };
        while (together < kTogether && !later.empty() && put(later.back())) later.pop_back();
        while (together < kTogether && next < words.size()) {
            if (!put(words[next])) later.push_back(words[next]);
            ++next;
        }
        a.jr(ra);
        a.nop();
    }
    std::printf("%s: %zu instructions, %zu words\n", name.c_str(), all.size(), words.size());
    return write_guest(folder, name, a.program(profile, name), settings);
}

}  // namespace nue::legacy::mips::test
