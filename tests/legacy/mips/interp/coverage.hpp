// Whether the interpreter knows the same instructions as the recompiler: every word of translator.hpp is given to both. Not what they do with it (differential.hpp), only whether they know it, and what it costs in
// guest time.
#pragma once

#include "emit/flow_cost.hpp"
#include "nue_test.h"
#include "run.hpp"
#include "translator.hpp"
#include "windows.hpp"

#include <map>

namespace nue::legacy::mips::test {

// 256 bytes that are everywhere, for the instruction and the one behind it. Everything else that a program does with memory goes to the host.
template <bool Big> struct Nowhere {
    static constexpr bool big_endian = Big, has_devices = true;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t address) { return address & 0xFFu; }
    static constexpr bool is_device(uint32_t) { return true; }
};

template <class Context, bool Big = false> void compare_coverage(Profile profile) {
    using Memory = Nowhere<Big>;
    InterpreterOptions options;
    options.profile = profile;
    const Interpreter<Context, Memory> interpreter(nullptr, options);
    Translator translator(profile);
    Recorder<Context, Memory> host;
    alignas(16) uint8_t memory[512] = {};
    host.memory = memory;
    Context ctx{};
    uint64_t state = 7;
    const auto random = [&state] { state += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state)); };

    unsigned both = 0, neither = 0, only_translated = 0, only_interpreted = 0, other_time = 0;
    std::map<std::string, std::pair<unsigned, uint32_t>> lenient;        // words that the decoder refuses and the interpreter carries out, by the instruction that they would be
    std::map<RabbitizerInstrId, unsigned> known;
    every_word(random, [&](uint32_t word) {
        const recomp::Instruction i = translator.decode(word);
        const bool translated = translator.translates(i);

        host.clear();
        ctx = Context{};
        ctx.host = &host;
        ctx.pc = 0;
        store_memory<Memory, uint32_t>(memory, 0, word);
        store_memory<Memory, uint32_t>(memory, 4, 0);
        interp::Pending pending;
        interpreter.step(ctx, memory, pending);
        const bool interpreted = host.unknown.empty();

        if (translated) ++known[i.id];
        if (translated && interpreted) ++both;
        if (!translated && !interpreted) ++neither;
        if (translated && recomp::cycles(i) != interp::cost(profile, interp::Word{word}) && ++other_time <= 20) std::printf("  another time: %08X %s\n", unsigned(word), i.text().c_str());
        if (translated && !interpreted && ++only_translated <= 40) std::printf("  not interpreted: %08X %s\n", unsigned(word), i.text().c_str());
        if (!translated && interpreted) {
            if (i.valid && ++only_interpreted <= 40) std::printf("  no translation: %08X %s\n", unsigned(word), i.text().c_str());
            if (!i.valid) {
                char group[32];
                const unsigned op = word >> 26;
                if (op == 0x00 || op == 0x1C || op == 0x1F) std::snprintf(group, sizeof group, "%02X function %02X", op, unsigned(word & 63));
                else std::snprintf(group, sizeof group, "%02X rs %02X", op, unsigned(word >> 21 & 31));
                auto& entry = lenient[group];
                if (!entry.first++) entry.second = word;
            }
        }
    });
    std::printf("  %s: %zu instructions; words known to both %u, to neither %u; refused by the decoder and carried out:", profile_name(profile), known.size(), both, neither);
    for (const auto& [group, entry] : lenient) std::printf(" [%s: %u, as %08X]", group.c_str(), entry.first, unsigned(entry.second));
    std::printf("%s\n", lenient.empty() ? " none" : "");
    CHECK(lenient.empty());
    CHECK_EQ(only_translated, 0u);
    CHECK_EQ(only_interpreted, 0u);
    CHECK_EQ(other_time, 0u);
    CHECK(known.size() > 40);
}

}  // namespace nue::legacy::mips::test
