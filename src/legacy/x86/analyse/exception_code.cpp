// How a program uses its exception tables, and setjmp. Nothing here goes by name or by exact bytes: a frame is what `mov fs:[0], esp` closes, or a record whose address
// goes there after `mov` filled it, as other compilers do it; a helper that builds one for its caller is a function that installs a frame and comes back, and setjmp is the function that writes the registers a caller expects to keep, the stack pointer
// and its own return address to where its first argument points.
#include "analyse/exceptions.hpp"
#include "analyse/passes.hpp"

#include <algorithm>
#include <iterator>
#include <optional>

namespace nue::legacy::x86::tool {
namespace {
uint32_t word(const uint8_t* b) { return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24; }
uint32_t constant(const ZydisDecodedOperand& o) { return uint32_t(o.imm.value.u); }
bool is(const ZydisDecodedOperand& o, ZydisRegister r) { return is_register(o) && o.reg.value == r; }
int number(ZydisRegister r) { return r >= ZYDIS_REGISTER_EAX && r <= ZYDIS_REGISTER_EDI ? int(r - ZYDIS_REGISTER_EAX) : -1; }

// fs:[0], where the chain of frames begins
bool is_chain(const ZydisDecodedOperand& o) {
    return is_memory(o) && o.mem.segment == ZYDIS_REGISTER_FS && o.mem.base == ZYDIS_REGISTER_NONE && o.mem.index == ZYDIS_REGISTER_NONE && o.mem.disp.value == 0;
}

// The first bytes of a function: fewer when the section ends.
std::span<const uint8_t> beginning(const Program& program, uint32_t address, uint32_t most) {
    const Section* const s = program.find(address);
    if (!s || address - s->address >= s->bytes.size()) return {};
    const std::span<const uint8_t> b = std::span<const uint8_t>(s->bytes).subspan(address - s->address);
    return b.first(std::min<size_t>(b.size(), most));
}

// The instruction that ends where this one begins; not valid when none was read there.
Insn previous(const Unit& unit, uint32_t address) {
    const Section* const s = unit.program.find(address);
    const auto cover = s ? unit.cover.find(s) : unit.cover.end();
    if (cover != unit.cover.end()) {
        for (uint32_t n = 1; n <= ZYDIS_MAX_INSTRUCTION_LENGTH && n <= address - s->address; ++n) {
            if (cover->second[address - s->address - n] != Discovery::Begin) continue;
            const Insn i = unit.decoder->at(address - n);
            if (i.valid && i.d.length == n) return i;
        }
    }
    return {};
}

// ---- setjmp. What a register or a word of the stack holds, as far as it matters
struct Value {
    enum Kind : uint8_t { Other, Own, Stack, Argument, Return } kind = Other;   // Own: what register `n` held at entry. Stack: esp at entry + n. Return: the return address
    int32_t n = 0;
};

class SetjmpReader {
public:
    explicit SetjmpReader(const Unit& unit) : unit_(unit) {}

    bool recognises(uint32_t function) {
        // Four registers go to memory, whatever else happens: few functions begin with so many stores.
        const std::span<const uint8_t> b = beginning(unit_.program, function, 64);
        if (std::count(b.begin(), b.end(), uint8_t(0x89)) < 4) return false;
        for (int32_t n = 0; n < 8; ++n) r_[n] = {Value::Own, n};
        r_[X86_ESP] = {Value::Stack, 0};
        stack_.clear();
        stack_[0] = {Value::Return, 0};
        saved_ = 0;
        for (int n = 0; n < 40; ++n) {
            const Insn i = unit_.decoder->at(function);
            const Flow f = unit_.flow(i);
            if (f.kind != Flow::Next) return false;
            step(i);
            if (saved_ == kAll) return true;
            function = f.next;
        }
        return false;
    }

private:
    static constexpr unsigned kReturn = 1u << 8, kAll = 1u << X86_EBX | 1u << X86_ESI | 1u << X86_EDI | 1u << X86_EBP | 1u << X86_ESP | kReturn;
    const Unit& unit_;
    Value r_[8];
    std::map<int32_t, Value> stack_;
    unsigned saved_ = 0;

    Value on_stack(int32_t at) const {
        const auto known = stack_.find(at);
        return known != stack_.end() ? known->second : at >= 4 ? Value{Value::Argument, at} : Value{};
    }
    Value base_of(const ZydisDecodedOperand& o) const {
        const int base = number(o.mem.base);
        return base < 0 || o.mem.index != ZYDIS_REGISTER_NONE || o.mem.segment == ZYDIS_REGISTER_FS ? Value{} : r_[base];
    }
    Value load(const ZydisDecodedOperand& o) const {
        if (is_register(o)) { const int n = number(o.reg.value); return n < 0 ? Value{} : r_[n]; }
        if (!is_memory(o) || o.size != 32) return {};
        const Value base = base_of(o);
        return base.kind == Value::Stack ? on_stack(base.n + int32_t(o.mem.disp.value)) : Value{};
    }
    void store(const ZydisDecodedOperand& o, const Value& v) {
        if (is_register(o)) {
            const int n = number(ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LEGACY_32, o.reg.value));
            if (n >= 0) r_[n] = o.size == 32 ? v : Value{};
            return;
        }
        const Value base = base_of(o);
        if (base.kind == Value::Stack) stack_[base.n + int32_t(o.mem.disp.value)] = v;
        // The buffer comes on the stack, or in a register for conventions that begin there.
        if (base.kind != Value::Argument && !(base.kind == Value::Own && (base.n == X86_EAX || base.n == X86_ECX || base.n == X86_EDX))) return;
        if (v.kind == Value::Own) saved_ |= 1u << v.n;
        if (v.kind == Value::Stack) saved_ |= 1u << X86_ESP;
        if (v.kind == Value::Return) saved_ |= kReturn;
    }
    void step(const Insn& i) {
        Value& esp = r_[X86_ESP];
        switch (i.mnemonic()) {
        case ZYDIS_MNEMONIC_MOV: store(i.op[0], load(i.op[1])); return;
        case ZYDIS_MNEMONIC_LEA: {
            Value v = base_of(i.op[1]);
            v.n += int32_t(i.op[1].mem.disp.value);
            store(i.op[0], v.kind == Value::Stack || v.kind == Value::Argument ? v : Value{});
            return;
        }
        case ZYDIS_MNEMONIC_PUSH: {
            const Value v = load(i.op[0]);
            if (esp.kind == Value::Stack) stack_[esp.n -= 4] = v;
            return;
        }
        case ZYDIS_MNEMONIC_POP: {
            const Value v = esp.kind == Value::Stack ? on_stack(esp.n) : Value{};
            esp.n += 4;
            store(i.op[0], v);
            return;
        }
        default:
            for (unsigned n = 0; n < i.d.operand_count; ++n)
                if (is_register(i.op[n]) && (i.op[n].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0) store(i.op[n], {});
        }
    }
};

// ---- frames
// A function that installs a frame, does not take it away and returns: it is its caller's. `handler`: what the helper pushes for it.
bool builds_a_frame(const Unit& unit, uint32_t function, uint32_t& handler) {
    const std::span<const uint8_t> b = beginning(unit.program, function, 96);
    bool can_be = false;
    for (size_t n = 0; !can_be && n + 7 <= b.size(); ++n)                       // mov fs:[0], eax; mov fs:[0], r
        can_be = b[n] == 0x64 && ((b[n + 1] == 0xA3 && word(&b[n + 2]) == 0) || (b[n + 1] == 0x89 && (b[n + 2] & 0xC7) == 0x05 && word(&b[n + 3]) == 0));
    if (!can_be) return false;
    handler = 0;
    int installed = 0;
    bool reads = false, sets_ebp = false;
    for (int n = 0; n < 48; ++n) {
        const Insn i = unit.decoder->at(function);
        if (!i.valid) return false;
        if (i.mnemonic() == ZYDIS_MNEMONIC_PUSH && is_immediate(i.op[0]) && is_code(unit, constant(i.op[0]))) handler = constant(i.op[0]);
        for (unsigned k = 0; k < i.operands(); ++k) {
            if (!is_chain(i.op[k])) continue;
            if ((i.op[k].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0) ++installed; else reads = true;
        }
        sets_ebp = sets_ebp || writes(i, ZYDIS_REGISTER_EBP);
        const Flow f = unit.flow(i);
        if (f.kind == Flow::Return) return installed == 1 && reads && sets_ebp;
        if (f.kind != Flow::Next) return false;
        function = f.next;
    }
    return false;
}

// The handler of a C++ frame is a few instructions of the function's own: mov eax, the table; jmp to the one of the run time.
uint32_t table_of(const Unit& unit, uint32_t handler) {
    for (int n = 0; n < 16; ++n) {
        const Insn i = unit.decoder->at(handler);
        const Flow f = unit.flow(i);
        if (f.kind != Flow::Next && f.kind != Flow::Call) return 0;
        if (i.mnemonic() == ZYDIS_MNEMONIC_MOV && is(i.op[0], ZYDIS_REGISTER_EAX) && is_immediate(i.op[1]) && is_frame_table(unit.program, constant(i.op[1]))) return constant(i.op[1]);
        handler = i.end();
    }
    return 0;
}

struct Scan {
    const Unit& unit;
    ExceptionCode out{};
    enum class Kind : uint8_t { Other, Setjmp, Helper };
    struct Callee { Kind kind = Kind::Other; uint32_t handler = 0; };
    std::unordered_map<uint32_t, Callee> callees{};
    SetjmpReader setjmp_reader{unit};

    const Callee& callee(uint32_t function) {
        const auto [known, fresh] = callees.emplace(function, Callee{});
        Callee& c = known->second;
        if (!fresh) return c;
        for (int n = 0; n < 4; ++n) {                                           // through the jumps of a linker's table
            if (unit.options.setjmp_functions.contains(function)) { c.kind = Kind::Setjmp; return c; }
            const std::span<const uint8_t> b = beginning(unit.program, function, 5);
            if (b.size() < 5 || b[0] != 0xE9) break;
            function += 5 + word(&b[1]);
        }
        if (!is_code(unit, function)) return c;
        if (setjmp_reader.recognises(function)) c.kind = Kind::Setjmp;
        else if (builds_a_frame(unit, function, c.handler)) c.kind = Kind::Helper;
        return c;
    }

    void call(uint32_t at, uint32_t target) {
        const Callee c = callee(target);
        if (c.kind == Kind::Setjmp) out.setjmp_calls[at] = at + 5;
        if (c.kind == Kind::Helper) helped(at, c.handler);
    }

    // push size; push scope table; call __SEH_prolog - or mov eax, handler; call __EH_prolog
    void helped(uint32_t site, uint32_t handler) {
        uint32_t pushed = 0, in_eax = 0;
        bool a_push = false, an_eax = false;
        uint32_t at = site;
        for (int n = 0; n < 8; ++n) {
            const Insn i = previous(unit, at);
            if (!i.valid || unit.flow(i).kind != Flow::Next) break;
            at = i.address;
            if (i.mnemonic() == ZYDIS_MNEMONIC_PUSH && !a_push) {
                a_push = true;
                if (is_immediate(i.op[0])) pushed = constant(i.op[0]);
            }
            if (writes(i, ZYDIS_REGISTER_EAX) && !an_eax) {
                an_eax = true;
                if (i.mnemonic() == ZYDIS_MNEMONIC_MOV && is_immediate(i.op[1])) in_eax = constant(i.op[1]);
            }
        }
        ScopeTable t;
        if (pushed && read_scope_table(unit, pushed, {}, t)) {
            out.scopes[site] = pushed;
            if (handler) out.handlers.insert(handler);
        } else if (in_eax && is_code(unit, in_eax)) {
            if (const uint32_t table = table_of(unit, in_eax)) {
                out.frames[site] = table;
                out.handlers.insert(in_eax);
            }
        }
    }

    // mov fs:[0], esp. What was pushed before it, the last first: the frame that was there, the handler, and what the handler wants: a scope table and -1, or -1.
    void installs(uint32_t site) {
        std::vector<ZydisDecodedOperand> pushed;
        uint32_t at = site;
        for (int n = 0; n < 24 && pushed.size() < 4; ++n) {
            const Insn i = previous(unit, at);
            if (!i.valid || unit.flow(i).kind != Flow::Next) break;
            at = i.address;
            if (i.mnemonic() == ZYDIS_MNEMONIC_PUSH) pushed.push_back(i.op[0]);
            else if (writes(i, ZYDIS_REGISTER_ESP)) break;
        }
        std::vector<std::optional<uint32_t>> words;
        for (const ZydisDecodedOperand& o : pushed) words.push_back(is_immediate(o) ? std::optional(constant(o)) : std::nullopt);
        words.resize(4);
        frame(site, words[1], words[2], words[3]);
    }
    // lea r, [ebp - n]; mov fs:[0], r, and before that a mov of a constant into each word of the record at ebp - n, which the code reaches through ebp or through r.
    void installs_record(uint32_t site, ZydisRegister r) {
        std::vector<Insn> before;                                               // the last first
        for (uint32_t at = site; before.size() < 32; at = before.back().address) {
            const Insn i = previous(unit, at);
            if (!i.valid || unit.flow(i).kind != Flow::Next) break;
            before.push_back(i);
        }
        const auto address = std::find_if(before.begin(), before.end(), [&](const Insn& i) { return writes(i, r); });
        if (address == before.end() || address->mnemonic() != ZYDIS_MNEMONIC_LEA || address->op[1].mem.index != ZYDIS_REGISTER_NONE) return;
        const ZydisRegister base = address->op[1].mem.base;
        const int64_t record = address->op[1].mem.disp.value;
        std::optional<uint32_t> words[4];
        bool through = true;                                                    // r is the address of the record from the lea on
        for (const Insn& i : before) {
            if (base == ZYDIS_REGISTER_NONE || writes(i, base)) break;
            if (&i == &*address) through = false;
            const ZydisDecodedOperand& to = i.op[0];
            if (i.mnemonic() != ZYDIS_MNEMONIC_MOV || !is_memory(to) || to.size != 32 || to.mem.index != ZYDIS_REGISTER_NONE || !is_immediate(i.op[1])) continue;
            if (to.mem.base != base && !(through && to.mem.base == r)) continue;
            const int64_t n = to.mem.disp.value - (to.mem.base == base ? record : 0);
            if (n >= 0 && n < 16 && n % 4 == 0 && !words[n / 4]) words[n / 4] = constant(i.op[1]);
        }
        frame(site, words[1], words[2], words[3]);
    }
    // What a frame says: the handler, and for one with a scope table that table and the level outside of every __try.
    void frame(uint32_t site, std::optional<uint32_t> handler, std::optional<uint32_t> table, std::optional<uint32_t> level) {
        if (!handler || !is_code(unit, *handler)) return;
        out.handlers.insert(*handler);
        if (const uint32_t states = table_of(unit, *handler)) {
            out.frames[site] = states;
            return;
        }
        ScopeTable t;
        if (table && level == 0xFFFFFFFFu && read_scope_table(unit, *table, {}, t)) out.scopes[site] = *table;
    }
};
}  // namespace

bool writes(const Insn& i, ZydisRegister r) {
    for (unsigned n = 0; n < i.d.operand_count; ++n)
        if (is_register(i.op[n]) && (i.op[n].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0 && ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LEGACY_32, i.op[n].reg.value) == r) return true;
    return false;
}

// By the bytes: this is asked again in every round of the search, and a program has a million instructions.
ExceptionCode find_exception_code(const Unit& unit) {
    static constexpr uint8_t kInstall[] = {0x64, 0x89, 0x25, 0, 0, 0, 0};
    Scan scan{unit};
    ThrowTable thrown;
    for (const auto& [section, cover] : unit.cover) {
        const std::vector<uint8_t>& b = section->bytes;
        for (size_t at = 0; at + 5 <= b.size(); ++at) {
            if (cover[at] != Discovery::Begin) continue;
            const uint32_t address = section->address + uint32_t(at), operand = word(&b[at + 1]);
            if (b[at] == 0xE8) scan.call(address, address + 5 + operand);
            else if (b[at] == 0x68 || (b[at] & 0xF8) == 0xB8) {                 // push n; mov r, n
                if (read_throw_table(unit, operand, thrown)) scan.out.throw_tables.insert(operand);
                if (b[at] == 0xB8 && is_frame_table(unit.program, operand)) scan.out.frame_tables.insert(operand);
            } else if (b[at] == 0x64 && at + sizeof(kInstall) <= b.size()) {     // mov fs:[0], r
                if (std::equal(std::begin(kInstall), std::end(kInstall), b.begin() + ptrdiff_t(at))) scan.installs(address);
                else if (b[at + 1] == 0xA3 && word(&b[at + 2]) == 0) scan.installs_record(address, ZYDIS_REGISTER_EAX);
                else if (b[at + 1] == 0x89 && (b[at + 2] & 0xC7) == 0x05 && word(&b[at + 3]) == 0) scan.installs_record(address, ZydisRegister(ZYDIS_REGISTER_EAX + (b[at + 2] >> 3)));
            }
        }
    }
    return std::move(scan.out);
}

}  // namespace nue::legacy::x86::tool
