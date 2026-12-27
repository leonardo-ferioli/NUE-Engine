// A guest with exceptions: functions laid out as the console's compiler lays them out, with the frames below and the tables that go with them. The
// handlers of the real C run time are not here and are not needed: handlers.hpp has others with the same interface.
//
//   frame of __try            [ebp - 18h] esp to restore   [ebp - 14h] pointers to record and context   [ebp - 10h] the frame before   [ebp - 0Ch] handler
//                             [ebp - 8] scope table        [ebp - 4] level, -1 outside                  locals from [ebp - 1Ch] down
//   frame of try and catch    [ebp - 10h] esp to restore   [ebp - 0Ch] the frame before                 [ebp - 8] handler   [ebp - 4] state, -1 none
//                             locals from [ebp - 14h] down
#pragma once
#include "legacy/x86/asm.hpp"
#include "nue_legacy/x86/program.hpp"

#include <initializer_list>
#include <string>
#include <vector>

namespace exceptions_test {
using namespace x86_test;

inline constexpr uint32_t kNone = 0xFFFFFFFF;
inline constexpr uint32_t kTaken = 0xE0000001, kGoOn = 0xE0000002, kAny = 0xE0000003;       // codes that the guest raises
enum : int { kNotBelow = 3, kZero = 4, kNotZero = 5, kLessOrEqual = 14, kLess = 12, kSign = 8 };         // conditions of jcc

struct Guest : Asm {
    Asm data{0x30000};
    std::vector<std::string> scenes;                                            // functions that the test calls: `main` calls each one, so that the analysis finds it

    Guest() : Asm(0x11000) {
        for (const char* import : {"raise", "unwind", "host", "mark"}) variable(std::string("import.") + import, 1);
        variable("log.count", 1);
        variable("log", 64);
        variable("fault", 2);
        variable("total", 1);
        variable("buffers", 16 * 8);
    }
    void variable(const std::string& name, uint32_t words) { data.label(name); while (words--) data.word(0); }
    Operand at_variable(const std::string& name, uint32_t offset = 0) const { return absolute(data.at(name) + offset); }

    void function(const std::string& name) { align(16); label(name); }
    void scene(const std::string& name) { function(name); scenes.push_back(name); }

    // ---- instructions by name; the rest goes in with raw()
    void mov(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_MOV, {a, b}); }
    void add(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_ADD, {a, b}); }
    void sub(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_SUB, {a, b}); }
    void cmp(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_CMP, {a, b}); }
    void test(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_TEST, {a, b}); }
    void lea(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_LEA, {a, b}); }
    void inc(const Operand& a) { op(ZYDIS_MNEMONIC_INC, {a}); }
    void dec(const Operand& a) { op(ZYDIS_MNEMONIC_DEC, {a}); }
    void pop(const Operand& a) { op(ZYDIS_MNEMONIC_POP, {a}); }
    void zero(const Operand& r) { op(ZYDIS_MNEMONIC_XOR, {r, r}); }
    void leave() { op(ZYDIS_MNEMONIC_LEAVE); }
    void drop(uint32_t words) { add(esp, imm(4 * words)); }                     // the arguments of a call
    void call_through(const Operand& a) { op(ZYDIS_MNEMONIC_CALL, {a}); }
    void import(const std::string& name) { call_slot(data.at("import." + name)); }
    void mov_eax(const std::string& name) { raw({0xB8}); address(name); }       // mov eax, offset name
    void push_minus_one() { raw({0x6A, 0xFF}); }
    void push_registers() { push(ebx); push(esi); push(edi); }
    void pop_registers() { pop(edi); pop(esi); pop(ebx); }

    // ---- fs:[0], the chain of frames
    void chain_to_eax() { raw({0x64, 0xA1}); word(0); }
    void eax_to_chain() { raw({0x64, 0xA3}); word(0); }
    void esp_to_chain() { raw({0x64, 0x89, 0x25}); word(0); }
    void ecx_to_chain() { raw({0x64, 0x89, 0x0D}); word(0); }
    void compare_eax_with_chain() { raw({0x64, 0x3B, 0x05}); word(0); }

    // Writes a number into the log; ecx is lost.
    void note(uint32_t n) {
        mov(ecx, at_variable("log.count"));
        mov(table(data.at("log"), ecx), imm(n));
        inc(at_variable("log.count"));
    }

    // ---- functions with __try
    void try_prologue(const std::string& scopes, uint32_t locals) {
        push(ebp);
        mov(ebp, esp);
        push_minus_one();
        push_label(scopes);
        push_label("block_handler");
        chain_to_eax();
        push(eax);
        esp_to_chain();
        sub(esp, imm(8 + 4 * locals));
        push_registers();
        mov(mem(ebp, -0x18), esp);
    }
    void try_prologue_by_helper(const std::string& scopes, uint32_t locals) {
        push(8 + 4 * locals);
        push_label(scopes);
        call("try_prologue");
    }
    void try_epilogue() {
        mov(ecx, mem(ebp, -0x10));
        ecx_to_chain();
        pop_registers();
        mov(esp, ebp);
        pop(ebp);
        ret();
    }
    void level(uint32_t n) { mov(mem(ebp, -4), imm(n)); }                       // or the state, in the other kind of frame
    void except_block(const std::string& name) { label(name); mov(esp, mem(ebp, -0x18)); }
    void filter(const std::string& name, uint32_t answer) { label(name); mov(eax, imm(answer)); ret(); }
    struct Level { uint32_t outer; const char *filter, *handler; };             // filter null: a __finally block
    void scope_table(const std::string& name, std::initializer_list<Level> levels) {
        data.align(4, 0);
        data.label(name);
        for (const Level& l : levels) {
            data.word(l.outer);
            if (l.filter) data.address(l.filter); else data.word(0);
            data.address(l.handler);
        }
        data.label(name + ".end");
    }

    // ---- functions with try and catch
    enum Prologue { InPlace, ChainFirst, Helper };
    void catch_prologue(const std::string& handler, uint32_t locals, Prologue kind = InPlace) {
        if (kind == Helper) {
            mov_eax(handler);
            call("catch_prologue");
        } else {
            push(ebp);
            mov(ebp, esp);
            if (kind == ChainFirst) chain_to_eax();
            push_minus_one();
            push_label(handler);
            if (kind == InPlace) chain_to_eax();
            push(eax);
            esp_to_chain();
        }
        sub(esp, imm(4 + 4 * locals));
        push_registers();
        mov(mem(ebp, -0x10), esp);
    }
    void catch_epilogue() {
        mov(ecx, mem(ebp, -0x0C));
        ecx_to_chain();
        pop_registers();
        mov(esp, ebp);
        pop(ebp);
        ret();
    }
    void go_on_at(const std::string& name) { mov_eax(name); ret(); }            // the end of a catch block
    struct State { uint32_t next; const char* undo; };
    struct Try { uint32_t low, high, catch_high; int32_t object; const char* block; };      // object: where in the frame it is copied to
    // The function's own handler `name`, which hands `name`.states and `name`.tries to the one that all of them share.
    void states(const std::string& name, std::initializer_list<State> all, std::initializer_list<Try> tries) {
        align(16);
        label(name);
        mov_eax(name + ".table");
        jmp("state_handler");
        data.align(4, 0);
        data.label(name + ".table");
        data.word(0x19930520);
        data.word(uint32_t(all.size()));
        data.address(name + ".states");
        data.word(uint32_t(tries.size()));
        if (tries.size()) data.address(name + ".tries"); else data.word(0);
        data.word(0);
        data.word(0);
        data.label(name + ".states");
        for (const State& s : all) {
            data.word(s.next);
            if (s.undo) data.address(s.undo); else data.word(0);
        }
        data.label(name + ".tries");
        for (const Try& t : tries) {
            data.word(t.low);
            data.word(t.high);
            data.word(t.catch_high);
            data.word(1);
            data.address(std::string(t.block) + ".catch");
        }
        for (const Try& t : tries) {
            data.label(std::string(t.block) + ".catch");
            data.word(0);
            data.word(0);                                                       // catch (...)
            data.word(uint32_t(t.object));
            data.address(t.block);
        }
    }

    // ---- the whole, when everything is written
    nue::legacy::x86::Program program() {
        labels.insert(data.labels.begin(), data.labels.end());
        data.labels.insert(labels.begin(), labels.end());
        finish();
        data.finish();
        nue::legacy::x86::Program p;
        p.name = "guest";
        p.entry = at("main");
        p.sections.push_back({".text", base, uint32_t(out.size()), true, false, out});
        p.sections.push_back({".data", data.base, uint32_t(data.out.size()), false, true, data.out});
        p.imports.push_back({data.at("import.raise"), "test:raise", false, true});
        p.imports.push_back({data.at("import.unwind"), "test:unwind", false, true});
        p.imports.push_back({data.at("import.host"), "test:host", false, true});
        p.imports.push_back({data.at("import.mark"), "test:mark", false, true});
        return p;
    }
};

}  // namespace exceptions_test
