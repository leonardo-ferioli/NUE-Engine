// What the recompiler's decoder says about the general registers of an instruction (Instruction::reads and writes), against what the interpreter does with them. The analysis follows addresses through registers by it, and
// the load delay of the R3000A is written by it: an instruction that writes a register and does not say so leaves an old address standing, one that reads a register and does not say so sees a load too early.
#pragma once

#include "nue_test.h"
#include "stepper.hpp"
#include "translator.hpp"

#include <map>
#include <string>

namespace nue::legacy::mips::test {

template <class Context, bool Big = false> void compare_registers(Profile profile) {
    using Memory = Nowhere<Big>;
    constexpr unsigned kEach = 64;                                       // words of each instruction
    Translator translator(profile);
    Stepper<Context, Memory> one(profile), other(profile);
    uint64_t state = 11;
    const auto random = [&state] { state += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state)); };
    struct Seen { unsigned words = 0, says = 0, does = 0; uint32_t writes_more = 0, reads_more = 0, last = 0; };      // the last three: a word of which that is true, and any word
    std::map<RabbitizerInstrId, Seen> all;

    every_word(random, [&](uint32_t word) {
        recomp::Instruction i = translator.decode(word);
        if (!i.valid) i = translator.decode(word = translator.plain(word));
        if (!i.valid || i.id == RABBITIZER_INSTR_ID_cpu_syscall) return;                              // the host answers a system call in registers
        Seen& seen = all[i.id];
        if (seen.words >= kEach || !translator.translates(i)) return;
        ++seen.words;
        seen.last = word;
        const uint64_t seed = mixed(word) | 1;
        const uint32_t reads = i.reads(), writes = i.writes();
        one.step(word, seed);
        const uint32_t changed = one.changed();
        if (changed & ~writes) seen.writes_more = word;
        if (writes) ++seen.says;
        if (changed & writes) ++seen.does;

        // Again, with other values in everything that it is said not to read: what it does must be the same
        other.step(word, seed, reads);
        bool equal = same(one.pending, other.pending) && one.ctx.pc == other.ctx.pc && one.host.events.size() == other.host.events.size();
        for (size_t k = 0; equal && k < one.host.events.size(); ++k) {
            auto x = one.host.events[k], y = other.host.events[k];
            x.registers = y.registers = 0;                               // a digest of all of them
            equal = x == y;
        }
        for (unsigned n = 0; n < 32; ++n) if (changed >> n & 1 && n != one.pending.late) equal = equal && !std::memcmp(&one.ctx.r[n], &other.ctx.r[n], sizeof one.ctx.r[n]);
        std::memcpy(other.ctx.r, one.ctx.r, sizeof one.ctx.r);
        if (!equal || !differences(one.ctx, other.ctx).empty()) seen.reads_more = word;
    });

    unsigned wrong = 0;
    const auto complain = [&](const char* what, uint32_t word) { ++wrong; std::printf("  %s: %08X %s\n", what, unsigned(word), translator.decode(word).text().c_str()); };
    for (const auto& [id, seen] : all) {
        // sc and scd leave in rt whether they stored. The decoder does not say it (README.md of the module, "What the comparison found")
        if (seen.writes_more && id != RABBITIZER_INSTR_ID_cpu_sc && id != RABBITIZER_INSTR_ID_cpu_scd) complain("writes a register that it does not name", seen.writes_more);
        if (seen.reads_more) complain("reads a register that it does not name", seen.reads_more);
        if (seen.says >= 8 && !seen.does) complain("names a register as written and never writes it", seen.last);
    }
    std::printf("  %s: %zu instructions, %u wrong\n", profile_name(profile), all.size(), wrong);
    CHECK_EQ(wrong, 0u);
    CHECK(all.size() > 40);
}

}  // namespace nue::legacy::mips::test
