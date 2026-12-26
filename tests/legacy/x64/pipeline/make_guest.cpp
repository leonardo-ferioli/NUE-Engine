// Writes the guest of the pipeline test: functions assembled here, their addresses as a configuration for the recompiler and as a header for the test.
//   guest.bin guest.toml guest_places.h     bad.bin: code that runs into bytes that are no instruction
#include "support/assembler.hpp"

#include <string>

using namespace nue::x64test;

static void write(const std::string& path, const void* data, size_t bytes) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(data, 1, bytes, f) != bytes || std::fclose(f) != 0) { std::printf("cannot write %s\n", path.c_str()); std::exit(1); }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string out = std::string(argv[1]) + "/";
    const Operand rax = gpr(64, 0), rcx = gpr(64, 1), rdx = gpr(64, 2), rbx = gpr(64, 3), rdi = gpr(64, 7), rsi = gpr(64, 6), eax = gpr(32, 0), ecx = gpr(32, 1), edx = gpr(32, 2);
    Assembler a;
    std::string places = "#pragma once\n#include <cstdint>\n", toml = "raw = true\nfunctions = [\n", tables = "jump_tables = [\n";
    const auto function = [&](const char* name) {
        a.align(16);
        const Label l = a.here();
        char text[128];
        std::snprintf(text, sizeof text, "inline constexpr uint64_t k_%s = 0x%zx;\n", name, a.place(l));
        places += text;
        std::snprintf(text, sizeof text, "    0x%zx,\n", a.place(l));
        toml += text;
        return l;
    };

    function("add");                                   // uint64_t add(a, b)
    a.op(ZYDIS_MNEMONIC_LEA, {rax, mem(8, ZYDIS_REGISTER_RDI, 0, ZYDIS_REGISTER_RSI, 1)});
    a.ret();

    function("sum");                                   // uint32_t sum(const uint32_t* p, uint32_t n)
    {
        const Label loop = a.label(), end = a.label();
        a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
        a.op(ZYDIS_MNEMONIC_TEST, {gpr(32, 6), gpr(32, 6)});
        a.jump_if(kZero, end);
        a.bind(loop);
        a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(4, ZYDIS_REGISTER_RDI)});
        a.op(ZYDIS_MNEMONIC_ADD, {rdi, imm(4)});
        a.op(ZYDIS_MNEMONIC_DEC, {gpr(32, 6)});
        a.jump_if(kNotZero, loop);
        a.bind(end);
        a.ret();
    }

    const Label factorial = function("factorial");     // recursion, saved registers, a real return address on the stack
    {
        const Label more = a.label();
        a.op(ZYDIS_MNEMONIC_CMP, {rdi, imm(1)});
        a.jump_if(kAbove, more);
        a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(1)});
        a.ret();
        a.bind(more);
        a.op(ZYDIS_MNEMONIC_PUSH, {rbx});
        a.op(ZYDIS_MNEMONIC_MOV, {rbx, rdi});
        a.op(ZYDIS_MNEMONIC_DEC, {rdi});
        a.call(factorial);
        a.op(ZYDIS_MNEMONIC_IMUL, {rax, rbx});
        a.op(ZYDIS_MNEMONIC_POP, {rbx});
        a.ret();
    }

    function("apply");                                 // uint64_t apply(uint64_t (*f)(uint64_t), uint64_t x): f(x) + 1, through a pointer in memory
    a.op(ZYDIS_MNEMONIC_PUSH, {rdi});
    a.op(ZYDIS_MNEMONIC_MOV, {rdi, rsi});
    a.op(ZYDIS_MNEMONIC_CALL, {mem(8, ZYDIS_REGISTER_RSP)});
    a.op(ZYDIS_MNEMONIC_INC, {rax});
    a.op(ZYDIS_MNEMONIC_POP, {rcx});
    a.ret();

    function("tail");                                  // the same as a jump: the called function returns to our caller
    a.op(ZYDIS_MNEMONIC_MOV, {rax, rdi});
    a.op(ZYDIS_MNEMONIC_MOV, {rdi, rsi});
    a.op(ZYDIS_MNEMONIC_JMP, {rax});

    function("choose");                                // a switch as clang writes it: a table of offsets from the table itself
    {
        const Label table = a.label(), other = a.label();
        Label cases[4];
        for (Label& l : cases) l = a.label();
        a.op(ZYDIS_MNEMONIC_CMP, {gpr(32, 7), imm(3)});
        a.jump_if(kAbove, other);
        a.op(ZYDIS_MNEMONIC_MOV, {ecx, gpr(32, 7)});
        a.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, table)});
        a.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RCX, 4)});
        a.op(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
        const size_t jump = a.bytes.size();
        a.op(ZYDIS_MNEMONIC_JMP, {rcx});
        for (int i = 0; i < 4; ++i) { a.bind(cases[i]); a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(10 * i + 7)}); a.ret(); }
        a.bind(other);
        a.op(ZYDIS_MNEMONIC_MOV, {rax, imm(-1)});
        a.ret();
        a.align(4);
        a.bind(table);
        for (const Label l : cases) a.relative_to(l, table);
        char text[128];
        std::snprintf(text, sizeof text, "    { jump = 0x%zx, table = 0x%zx, count = 4, kind = \"relative\" },\n", jump, a.place(table));
        tables += text;
    }

    function("divide");                                // quotient in rax, remainder in rdx, and the larger of the two operands in rcx
    a.op(ZYDIS_MNEMONIC_MOV, {rcx, rdi});
    a.op(ZYDIS_MNEMONIC_CMP, {rsi, rdi});
    a.op(ZYDIS_MNEMONIC_CMOVNLE, {rcx, rsi});
    a.op(ZYDIS_MNEMONIC_MOV, {rax, rdi});
    a.op(ZYDIS_MNEMONIC_CQO);
    a.op(ZYDIS_MNEMONIC_IDIV, {rsi});
    a.ret();

    function("thread_word");                           // what lies at fs:0x10
    a.op(ZYDIS_MNEMONIC_MOV, {rax, mem(8, ZYDIS_REGISTER_NONE, 0x10)}, ZYDIS_ATTRIB_HAS_SEGMENT_FS);
    a.ret();

    function("where");                                 // call to the next instruction: its own address
    a.raw({0xE8, 0, 0, 0, 0});
    a.op(ZYDIS_MNEMONIC_POP, {rax});
    a.ret();

    function("overlap");                               // two entries into one function; the first jumps into the middle of the loop
    {
        const Label middle = a.label(), top = a.label();
        a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
        a.jump(middle);
        a.bind(top);
        a.op(ZYDIS_MNEMONIC_ADD, {rax, imm(3)});
        a.bind(middle);
        a.op(ZYDIS_MNEMONIC_SUB, {rdi, imm(1)});
        a.jump_if(kNoSign, top);
        a.ret();
    }

    function("system");                                // syscall, cpuid, ud2
    a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(20)});
    a.op(ZYDIS_MNEMONIC_SYSCALL);
    a.op(ZYDIS_MNEMONIC_UD2);

    function("leave_far");                             // rsp set to rdi, then ret: what the last step of an unwinder does
    a.op(ZYDIS_MNEMONIC_MOV, {gpr(64, 4), rdi});
    a.ret();
    (void)edx;

    a.finish();
    write(out + "guest.bin", a.bytes.data(), a.bytes.size());
    toml += "]\n" + tables + "]\n";
    write(out + "guest.toml", toml.data(), toml.size());
    write(out + "guest_places.h", places.data(), places.size());
    const uint8_t bad[] = {0x48, 0x89, 0xF8, 0x74, 0x01, 0xC3, 0x06, 0x06};      // mov rax, rdi; je +1; ret; then 06, which 64-bit code does not have
    write(out + "bad.bin", bad, sizeof bad);
    return 0;
}
