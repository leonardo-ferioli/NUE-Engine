// The words of 32-bit code for guest registers in local variables: what each macro of nue_legacy/arm/a32/code.h and each function that is given the context does to the
// registers. How the pass works: tool/locals/README.md.
//
// A new word of the emitter that takes `c` belongs in this list too. Until it is there, functions with it stay in the context, and the tool says so in a note.
#include "a32/passes/passes.hpp"
#include "tool/locals/locals.hpp"

#include <charconv>
#include <unordered_map>

namespace nue::legacy::arm::tool {
namespace locals {
namespace {
// r0 to r14 by their number, then the flags. r15 stays in the context: it is a word between functions and the console, not a register of the text.
enum : uint32_t { kLink = 14, kN = 15, kZ, kC, kV, kQ, kGe, kCount };
constexpr const char* kFlags[] = {"n", "z", "c", "v", "q", "ge"};

Set some(std::initializer_list<uint32_t> list) { Set s; for (const uint32_t k : list) s.set(k); return s; }
Set range(uint32_t from, uint32_t to) { Set s; for (uint32_t k = from; k <= to; ++k) s.set(k); return s; }

class A32 final : public Machine {
public:
    explicit A32(const Ways& ways) : Machine(ways) {
        const Set all = range(0, kGe), nzcv = range(kN, kV), flags = range(kN, kGe), link = some({kLink});
        // The Procedure Call Standard: r4 to r11 and r13 come back as they were. The flags and the GE bits do not outlive a call or a return; Q stays set until somebody clears it.
        const Set kept = ways.convention ? range(4, 11) | some({13}) : Set(), lost = ways.convention ? nzcv | some({kGe}) : Set();

        const auto hook = [&](std::string_view name, const Set& sees, const Set& changes) { Word w; w.sees = sees; w.changes = changes; words_[name] = w; };
        const auto leave = [&](std::string_view name, const Set& sees, bool rare) { Word w; w.sees = sees; w.leaves = true; w.rare = rare; words_[name] = w; };
        const auto memory = [&](std::string_view name, Word::Memory m) { Word w; w.memory = m; words_[name] = w; };

        for (const std::string_view name : {"A32_CALL", "A32_CALL_KEY"}) hook(name, all & ~link & ~lost, all & ~kept);           // r14 is written by the call
        for (const std::string_view name : {"A32_CALL_OPEN", "A32_CALL_KEY_OPEN"}) hook(name, all & ~link, all);
        for (const std::string_view name : {"A32_CALL_CLOSE", "A32_SVC", "A32_MRC", "A32_MCR", "A32_CPS", "A32_SRS", "a32_set_status", "a32_set_user_register"}) hook(name, all, all);
        hook("A32_VMSR", all, all);                                                 // nobody looks, but what was calculated before and what is behind must not meet: locals.cpp
        hook("a32_status", flags, {});
        hook("a32_saved_status", flags, {});                                                                                   // of a mode without one: the status itself
        hook("a32_user_register", range(8, 14), {});
        hook("a32_set_nzcv", {}, nzcv);
        leave("A32_RETURN", all & ~lost, false);
        leave("return", all & ~lost, false);
        for (const std::string_view name : {"A32_JUMP", "A32_TAIL", "A32_TAIL_KEY", "A32_EXCEPTION_RETURN", "A32_RFE"}) leave(name, all, false);
        for (const std::string_view name : {"A32_UNDEFINED", "A32_UNIMPLEMENTED", "A32_SWITCH_MISS"}) leave(name, all, true);
        words_["A32_POLL"].poll = true;
        for (const std::string_view name : {"A32_LDR", "A32_LDRB", "A32_LDRSB", "A32_LDRH", "A32_LDRSH", "A32_LD32", "A32_LDREX", "A32_LDREXB", "A32_LDREXH", "A32_LDREXD"}) memory(name, Word::Read);
        for (const std::string_view name : {"A32_STR", "A32_STRB", "A32_STRH", "A32_ST32", "A32_STREX", "A32_STREXB", "A32_STREXH", "A32_STREXD"}) memory(name, Word::Write);
        memory("A32_SWP", Word::Both);
        memory("A32_SWPB", Word::Both);
        memory("A32_ALIGNED", Word::Aligned);
        // Fields of the context that no register is: the depth of calls, the time that is left, a reservation, the status of the VFP and of the other modes.
        for (const std::string_view name : {"A32_CALL_DONE", "A32_CAME_BACK_TO", "A32_SPEND", "A32_CLREX", "A32_WAIT", "A32_VFP_LEN", "a32_has_saved_status", "a32_set_saved_status"}) words_[name];
    }

    std::string_view function() const override { return "A32_FUNC"; }
    uint32_t registers() const override { return kCount; }
    const Word* word(std::string_view name) const override { const auto w = words_.find(name); return w == words_.end() ? nullptr : &w->second; }
    bool reference(uint32_t reg) const override { return reg == kQ || reg == kGe; }                 // a32_qadd(.., c.q), a32_uadd8(.., c.ge)
    bool rounds(std::string_view name) const override { return name.starts_with("a32_v"); }         // vfp.h

    Place place(const Text& t, size_t at) const override {
        Place p;
        const std::string_view field = t[at + 2];
        p.tokens = 3;
        if (field == "r") {
            const std::string_view number = t[at + 4];
            uint32_t n = 99;
            if (t[at + 3] != "[" || t[at + 5] != "]" || std::from_chars(number.data(), number.data() + number.size(), n).ptr != number.data() + number.size() || n > 15) return p;
            p.tokens = 6;
            p.kind = n == 15 ? Place::Other : Place::Register;
            p.number = n;
            p.local = names(n)[0];
            return p;
        }
        for (uint32_t k = 0; k < std::size(kFlags); ++k) if (field == kFlags[k]) {
            p.kind = Place::Register;
            p.number = kN + k;
            p.local = names(p.number)[0];
            return p;
        }
        for (const std::string_view other : {"tls", "fpscr", "s", "d", "sw", "dw"}) if (field == other) p.kind = Place::Other;
        return p;
    }

    std::string declaration(uint32_t reg, bool loaded) const override { return "[[maybe_unused]] uint32_t " + names(reg)[0] + " = " + (loaded ? field(reg) : "0") + ";"; }
    std::string load(uint32_t reg) const override { return names(reg)[0] + " = " + field(reg) + ";"; }
    std::string store(uint32_t reg) const override { return field(reg) + " = " + names(reg)[0] + ";"; }
    std::vector<std::string> names(uint32_t reg) const override { return {reg < kN ? "r" + std::to_string(reg) + "_" : reg < kCount ? std::string(kFlags[reg - kN]) + "_" : std::string()}; }

    std::string guard(Word::Memory kind, const std::vector<std::string>& arguments, const std::string& last, const std::string& store) const override {
        const std::string& a = arguments[0];
        if (kind == Word::Aligned) return "A32_SHOW_IF((" + a + ") & ((" + (arguments.size() > 1 ? arguments[1] : std::string("4")) + ") - 1u), " + store + ");";
        std::string condition;
        const auto ask = [&](const char* pages, const std::string& address) { condition += (condition.empty() ? "" : " || ") + std::string("a32_is_device<A32_M>(c.") + pages + ", " + address + ")"; };
        if (kind != Word::Write) { ask("read_pages", a); if (last != a) ask("read_pages", last); }
        if (kind != Word::Read) { ask("write_pages", a); if (last != a) ask("write_pages", last); }
        return "A32_SHOW_IF(" + condition + ", " + store + ");";
    }
    std::string poll(const std::vector<std::string>& arguments, const std::string& store, const std::string& load) const override {
        return "A32_POLL_KEEPING(" + arguments[0] + ", " + (arguments.size() > 1 ? arguments[1] : std::string("0")) + ", " + store + ", " + load + ");";
    }
    Set choose(const std::vector<double>& gain) const override {
        if (!ways().general) return {};
        return best(gain, 0, kN, ways().general) | best(gain, kN, kCount - kN, kCount);
    }

private:
    static std::string field(uint32_t reg) { return reg < kN ? "c.r[" + std::to_string(reg) + "]" : std::string("c.") + kFlags[reg - kN]; }
    std::unordered_map<std::string_view, Word> words_;
};
}  // namespace

std::unique_ptr<Machine> a32_machine(const Ways& ways) { return std::make_unique<A32>(ways); }

constinit const std::string_view a32_helpers = R"(// Registers in local variables (registers_as_locals). A port can define each of the two macros before: the first shows the registers when `condition` says that somebody is
// about to look, the second is A32_POLL with the registers stored before the console is asked and loaded when it has answered.
#ifndef A32_SHOW_IF
#define A32_SHOW_IF(condition, ...) do { if (condition) [[unlikely]] { __VA_ARGS__ } } while (0)
#endif
#ifndef A32_POLL_KEEPING
#define A32_POLL_KEEPING(cost, here, store, load) do { if ((c.budget -= (cost)) <= 0) [[unlikely]] { store A32_POLL(0, here); load } } while (0)
#endif
template <A32Memory model> [[gnu::always_inline]] inline bool a32_is_device(const uint8_t* const* pages, uint32_t a) {
    return model == A32Memory::Pages && (a >= kA32PagedBytes || !pages[a >> kA32PageShift]);
}

)";
}  // namespace locals

namespace a32 {
// For who calls the emitter without the tool: every register that saves something, and nothing taken for granted about calls. The tool itself runs the pass when all
// functions are written (tool/keep.cpp), with what its options say.
void registers_to_locals(const CodeFunction&, std::string& text) { locals::to_locals(*locals::a32_machine({.general = 15, .vectors = 0, .convention = false, .pages = true}), text); }
}  // namespace a32

}  // namespace nue::legacy::arm::tool
