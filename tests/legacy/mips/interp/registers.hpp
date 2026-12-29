// What the recompiler's decoder says about the general registers of an instruction (Instruction::reads and writes), against what the interpreter does with them. The analysis follows addresses through registers by it, and
// the load delay of the R3000A is written by it: an instruction that writes a register and does not say so leaves an old address standing, one that reads a register and does not say so sees a load too early.
#pragma once

#include "nue_test.h"
#include "stepper.hpp"
#include "translator.hpp"

#include <cstring>
#include <map>
#include <vector>

namespace nue::legacy::mips::test {

template <class Context, bool Big = false> void compare_registers(Profile profile) {
    using Memory = Nowhere<Big>;
    constexpr unsigned kEach = 64;                                       // words of each instruction
    Translator translator(profile);
    Stepper<Context, Memory> one(profile), other(profile);
    uint64_t state = 11;
    const auto random = [&state] { state += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state)); };
    struct Seen { std::vector<uint32_t> words; uint32_t count = 0; };
    std::map<RabbitizerInstrId, Seen> all;
    every_word(random, [&](uint32_t word) {
        recomp::Instruction i = translator.decode(word);
        if (!i.valid) i = translator.decode(word = translator.plain(word));
        if (!i.valid || i.id == RABBITIZER_INSTR_ID_cpu_syscall || !translator.translates(i)) return;                                          // the host answers a system call in registers
        Seen& seen = all[i.id];
        ++seen.count;                                                    // each word that there is has the same chance to be among the kEach
        if (seen.words.size() < kEach) seen.words.push_back(word);
        else if (const uint32_t place = random() % seen.count; place < kEach) seen.words[place] = word;
    });

    unsigned wrong = 0;
    const auto complain = [&](const char* what, uint32_t word) { ++wrong; std::printf("  %s: %08X %s\n", what, unsigned(word), translator.decode(word).text().c_str()); };
    for (const auto& [id, seen] : all) {
        unsigned says = 0, does = 0;
        uint32_t writes_more = 0, reads_more = 0;                        // a word of which that is true
        for (const uint32_t word : seen.words) {
            const recomp::Instruction i = translator.decode(word);
            const uint64_t seed = mixed(word) | 1;
            one.step(word, seed);
            const uint32_t writes = i.writes(), changed = one.changed();
            if (changed & ~writes) writes_more = word;
            if (writes) ++says;
            if (changed & writes) ++does;

            // Again, with other values in everything that it is said not to read: what it does must be the same
            other.step(word, seed, i.reads());
            bool equal = same(one.pending, other.pending) && one.ctx.pc == other.ctx.pc && one.host.events.size() == other.host.events.size();
            for (size_t k = 0; equal && k < one.host.events.size(); ++k) {
                auto x = one.host.events[k], y = other.host.events[k];
                x.registers = y.registers = 0;                           // a digest of all of them
                equal = x == y;
            }
            for (unsigned n = 0; n < 32; ++n) if (changed >> n & 1 && n != one.pending.late) {
                const size_t bytes = one.upper_kept(n) && other.upper_kept(n) ? 8 : sizeof one.ctx.r[n];
                equal = equal && !std::memcmp(&one.ctx.r[n], &other.ctx.r[n], bytes);
            }
            std::memcpy(other.ctx.r, one.ctx.r, sizeof one.ctx.r);
            if (!equal || !differences(one.ctx, other.ctx).empty()) reads_more = word;
        }
        // sc and scd leave in rt whether they stored. The decoder does not say it (README.md of the module, "What the comparison found")
        if (writes_more && id != RABBITIZER_INSTR_ID_cpu_sc && id != RABBITIZER_INSTR_ID_cpu_scd) complain("writes a register that it does not name", writes_more);
        if (reads_more) complain("reads a register that it does not name", reads_more);
        if (says >= 8 && !does) complain("names a register as written and never writes it", seen.words[0]);
    }
    std::printf("  %s: %zu instructions, %u wrong\n", profile_name(profile), all.size(), wrong);
    CHECK_EQ(wrong, 0u);
    CHECK(all.size() > 40);
}

}  // namespace nue::legacy::mips::test
