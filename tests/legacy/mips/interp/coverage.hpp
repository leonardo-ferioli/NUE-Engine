// Whether the interpreter knows the same instructions as the recompiler: every word of translator.hpp is given to both. Not what they do with it (differential.hpp), only whether they know it, and what it costs in
// guest time. And what the interpreter does with words that the recompiler's decoder refuses.
#pragma once

#include "emit/flow_cost.hpp"
#include "nue_test.h"
#include "run.hpp"
#include "translator.hpp"
#include "windows.hpp"

#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

// 256 bytes that are everywhere, for the instruction and the one behind it. Everything else that a program does with memory goes to the host.
template <bool Big> struct Nowhere {
    static constexpr bool big_endian = Big, has_devices = true;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t address) { return address & 0xFFu; }
    static constexpr bool is_device(uint32_t) { return true; }
};

// What the interpreter leaves behind after one word, with registers and answers of the host made from a number
template <class Context, class Memory> class Stepper {
public:
    explicit Stepper(Profile profile) : interpreter_(nullptr, options(profile)) { host.memory = memory_; }
    bool step(uint32_t word, uint64_t seed) {                            // whether it knows the word
        host.clear();
        ctx = Context{};
        pending = {};
        if (seed) for (const Field& f : fields(ctx)) {
            const std::string name = f.name;
            if (name != "r" && name != "f" && name != "v" && name != "vf" && name != "vi" && name != "hi" && name != "lo") continue;
            uint8_t* const to = static_cast<uint8_t*>(const_cast<void*>(f.data));
            for (size_t k = name == "r" || name == "vf" || name == "vi" ? f.bytes : 0; k < f.count * f.bytes; ++k) to[k] = uint8_t(mixed(seed + (k >> 3)) >> (k & 7) * 8);          // register 0 of these is fixed
        }
        ctx.host = &host;
        ctx.pc = 0;
        store_memory<Memory, uint32_t>(memory_, 0, word);
        store_memory<Memory, uint32_t>(memory_, 4, 0);
        interpreter_.step(ctx, memory_, pending);
        return host.unknown.empty();
    }
    Recorder<Context, Memory> host;
    Context ctx{};
    interp::Pending pending;
private:
    static InterpreterOptions options(Profile profile) {
        InterpreterOptions o;
        o.profile = profile;
        return o;
    }
    const Interpreter<Context, Memory> interpreter_;
    alignas(16) uint8_t memory_[512] = {};
};

// The words that the decoder refuses and the interpreter carries out. The decoder refuses an instruction with bits in a place where it has no field; the processors do not look there, and neither does the interpreter. So
// each of these words must be an instruction with such bits, and do what it does without them.
class Reserved {
public:
    explicit Reserved(const Translator& translator, Profile profile) : translator_(translator), mips1_(profile == Profile::r3000a || profile == Profile::iop) {}
    void saw(const recomp::Instruction& i) { example_.emplace(i.id, i.word); }                      // an instruction as it should be
    uint32_t without(const recomp::Instruction& i) {
        if (mips1_ && i.op() == 0x01) return (i.word & 0xFFE0FFFFu) | ((i.rt() & 0x1E) == 0x10 ? 0x10u | (i.rt() & 1) : i.rt() & 1) << 16;       // the R3000A has four of these: flow.hpp
        if (mips1_ && i.op() == 0x10 && i.rs() >= 0x10 && i.function() == 0x10) return 0x42000010;                                            // rfe
        const auto example = example_.find(i.id);
        if (example == example_.end()) return i.word;
        const auto [entry, fresh] = outside_.emplace(i.id, 0u);
        if (fresh) for (uint32_t bit = 1; bit < 1u << 26; bit <<= 1) {
            if (example->second & bit) continue;
            const recomp::Instruction other = translator_.decode(example->second | bit);
            if (other.id == i.id && !other.valid) entry->second |= bit;
        }
        return i.word & ~entry->second;
    }
private:
    const Translator& translator_;
    const bool mips1_;
    std::map<RabbitizerInstrId, uint32_t> example_, outside_;
};

template <class Context, bool Big = false> void compare_coverage(Profile profile) {
    using Memory = Nowhere<Big>;
    Translator translator(profile);
    Stepper<Context, Memory> one(profile), other(profile);
    Reserved reserved(translator, profile);
    uint64_t state = 7;
    const auto random = [&state] { state += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state)); };

    unsigned both = 0, neither = 0, only_translated = 0, only_interpreted = 0, other_time = 0, not_the_same = 0;
    std::vector<uint32_t> refused;                                       // by the decoder, and the interpreter carries them out
    std::map<RabbitizerInstrId, unsigned> known;
    every_word(random, [&](uint32_t word) {
        const recomp::Instruction i = translator.decode(word);
        const bool translated = translator.translates(i), interpreted = one.step(word, 0);
        if (translated) { ++known[i.id]; reserved.saw(i); }
        if (translated && interpreted) ++both;
        if (!translated && !interpreted) ++neither;
        if (translated && recomp::cycles(i) != interp::cost(profile, interp::Word{word}) && ++other_time <= 20) std::printf("  another time: %08X %s\n", unsigned(word), i.text().c_str());
        if (translated && !interpreted && ++only_translated <= 40) std::printf("  not interpreted: %08X %s\n", unsigned(word), i.text().c_str());
        if (!translated && interpreted) {
            if (!i.valid) refused.push_back(word);
            else if (++only_interpreted <= 40) std::printf("  no translation: %08X %s\n", unsigned(word), i.text().c_str());
        }
    });
    std::map<RabbitizerInstrId, unsigned> shown;
    unsigned long_codes = 0;
    for (const uint32_t word : refused) {
        const recomp::Instruction i = translator.decode(word);
        if (i.id == RABBITIZER_INSTR_ID_cpu_syscall) { ++long_codes; continue; }                       // the decoder gives its code ten bits; it has twenty, and the host gets all of them (host.hpp)
        const uint32_t plain = reserved.without(i);
        std::string text;
        if (!translator.decode(plain).valid) text = "no instruction with other bits either";
        else {
            const uint64_t seed = mixed(word) | 1;
            one.step(word, seed);
            other.step(plain, seed);
            text = differences(one.ctx, other.ctx);
            const interp::Pending &p = one.pending, &q = other.pending;
            if (p.slot != q.slot || p.taken != q.taken || p.target != q.target || p.late != q.late || p.late_value != q.late_value || p.compared != q.compared) text += " it leaves something else for the next one";
            bool asked = one.host.events.size() == other.host.events.size();
            for (size_t k = 0; asked && k < one.host.events.size(); ++k) {
                auto x = one.host.events[k], y = other.host.events[k];
                if (!std::strcmp(x.what, "cop0")) { x.value &= 63; y.value &= 63; }                  // the host gets the whole word
                asked = x == y;
            }
            if (!asked) text += " the host is asked something else";
        }
        if (!text.empty() && ++not_the_same && ++shown[i.id] <= 3) std::printf("  %08X, as %08X %s: %s\n", unsigned(word), unsigned(plain), translator.decode(plain).text().c_str(), text.c_str());
    }
    std::printf("  %s: %zu instructions; words known to both %u, to neither %u; with bits that their instruction does not have %zu, of them different %u; system calls with a long code %u\n", profile_name(profile), known.size(), both, neither,
                refused.size() - long_codes, not_the_same, long_codes);
    CHECK_EQ(only_translated, 0u);
    CHECK_EQ(only_interpreted, 0u);
    CHECK_EQ(other_time, 0u);
    CHECK_EQ(not_the_same, 0u);
    CHECK(known.size() > 40);
}

}  // namespace nue::legacy::mips::test
