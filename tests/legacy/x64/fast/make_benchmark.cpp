// Writes the guest of benchmark.cpp: loops as a compiler for System V writes them. benchmark.bin benchmark_places.h benchmark.toml, and unordered.toml, where all
// functions are in `plain_memory`: on ARM64 their loads and stores then ask for no order.
//
//   uint64_t integers(uint32_t* words /*1024*/, uint64_t passes)            a hash over an array that it changes: loads, stores, multiplications, a branch
//   void floats(float (*vectors)[4] /*256*/, const float* matrix, uint64_t passes)       a matrix by vectors
//   uint64_t calls(uint64_t n)                                              Fibonacci's numbers the slow way: calls, saved registers, the stack
//   uint64_t jumps(uint64_t n)                                              two functions that jump to each other n times and return once
#include "support/assembler.hpp"

#include <string>

using namespace nue::x64test;

static void save(const std::string& path, const void* data, size_t bytes) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(data, 1, bytes, f) != bytes || std::fclose(f) != 0) { std::printf("cannot write %s\n", path.c_str()); std::exit(1); }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string out = std::string(argv[1]) + "/";
    const Operand rax = gpr(64, 0), rbx = gpr(64, 3), rbp = gpr(64, 5), rsi = gpr(64, 6), rdi = gpr(64, 7), r9 = gpr(64, 9), rdx = gpr(64, 2);
    const Operand eax = gpr(32, 0), ecx = gpr(32, 1), edx = gpr(32, 2), r8d = gpr(32, 8), r9d = gpr(32, 9);
    Assembler a;
    std::string places = "#pragma once\n#include <cstdint>\n", starts;
    const auto function = [&](const char* name, Label l = kNoLabel) {
        a.align(16);
        if (l == kNoLabel) l = a.label();
        a.bind(l);
        char text[128];
        std::snprintf(text, sizeof text, "inline constexpr uint64_t k_%s = 0x%zx;\n", name, a.place(l));
        places += text;
        std::snprintf(text, sizeof text, "    0x%zx,\n", a.place(l));
        starts += text;
        return l;
    };

    function("integers");
    {
        const Operand word = mem(4, ZYDIS_REGISTER_RDI, 0, ZYDIS_REGISTER_RCX, 4);
        a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(0x11C9DC5)});
        a.op(ZYDIS_MNEMONIC_XOR, {r9d, r9d});
        const Label pass = a.here();
        a.op(ZYDIS_MNEMONIC_XOR, {ecx, ecx});
        const Label next = a.here(), even = a.label();
        a.op(ZYDIS_MNEMONIC_MOV, {edx, word});
        a.op(ZYDIS_MNEMONIC_XOR, {eax, edx});
        a.op(ZYDIS_MNEMONIC_IMUL, {eax, eax, imm(0x1000193)});
        a.op(ZYDIS_MNEMONIC_MOV, {r8d, eax});
        a.op(ZYDIS_MNEMONIC_ROL, {r8d, imm(13)});
        a.op(ZYDIS_MNEMONIC_ADD, {r8d, ecx});
        a.op(ZYDIS_MNEMONIC_MOV, {word, r8d});
        a.op(ZYDIS_MNEMONIC_TEST, {eax, imm(0x100)});
        a.jump_if(kZero, even);
        a.op(ZYDIS_MNEMONIC_ADD, {r9, rax});
        a.bind(even);
        a.op(ZYDIS_MNEMONIC_INC, {ecx});
        a.op(ZYDIS_MNEMONIC_CMP, {ecx, imm(1024)});
        a.jump_if(kBelow, next);
        a.op(ZYDIS_MNEMONIC_DEC, {rsi});
        a.jump_if(kNotZero, pass);
        a.op(ZYDIS_MNEMONIC_ADD, {rax, r9});
        a.ret();
    }

    function("floats");
    {
        const Operand vector = mem(16, ZYDIS_REGISTER_RDI, 0, ZYDIS_REGISTER_RCX, 1);
        const Label pass = a.here();
        a.op(ZYDIS_MNEMONIC_XOR, {ecx, ecx});
        const Label next = a.here();
        a.op(ZYDIS_MNEMONIC_MOVAPS, {xmm(0), vector});
        for (unsigned i = 1; i < 4; ++i) {
            a.op(ZYDIS_MNEMONIC_MOVAPS, {xmm(i), xmm(0)});
            a.op(ZYDIS_MNEMONIC_SHUFPS, {xmm(i), xmm(i), imm(i * 0x55)});
            a.op(ZYDIS_MNEMONIC_MULPS, {xmm(i), mem(16, ZYDIS_REGISTER_RSI, 16 * int64_t(i))});
        }
        a.op(ZYDIS_MNEMONIC_SHUFPS, {xmm(0), xmm(0), imm(0)});
        a.op(ZYDIS_MNEMONIC_MULPS, {xmm(0), mem(16, ZYDIS_REGISTER_RSI)});
        a.op(ZYDIS_MNEMONIC_ADDPS, {xmm(0), xmm(1)});
        a.op(ZYDIS_MNEMONIC_ADDPS, {xmm(2), xmm(3)});
        a.op(ZYDIS_MNEMONIC_ADDPS, {xmm(0), xmm(2)});
        a.op(ZYDIS_MNEMONIC_MOVAPS, {vector, xmm(0)});
        a.op(ZYDIS_MNEMONIC_ADD, {ecx, imm(16)});
        a.op(ZYDIS_MNEMONIC_CMP, {ecx, imm(4096)});
        a.jump_if(kBelow, next);
        a.op(ZYDIS_MNEMONIC_DEC, {rdx});
        a.jump_if(kNotZero, pass);
        a.ret();
    }

    const Label calls = function("calls");
    {
        const Label more = a.label();
        a.op(ZYDIS_MNEMONIC_MOV, {rax, rdi});
        a.op(ZYDIS_MNEMONIC_CMP, {rdi, imm(2)});
        a.jump_if(kNotBelow, more);
        a.ret();
        a.bind(more);
        a.op(ZYDIS_MNEMONIC_PUSH, {rbp});
        a.op(ZYDIS_MNEMONIC_PUSH, {rbx});
        a.op(ZYDIS_MNEMONIC_MOV, {rbx, rdi});
        a.op(ZYDIS_MNEMONIC_DEC, {rdi});
        a.call(calls);
        a.op(ZYDIS_MNEMONIC_MOV, {rbp, rax});
        a.op(ZYDIS_MNEMONIC_LEA, {rdi, mem(8, ZYDIS_REGISTER_RBX, -2)});
        a.call(calls);
        a.op(ZYDIS_MNEMONIC_ADD, {rax, rbp});
        a.op(ZYDIS_MNEMONIC_POP, {rbx});
        a.op(ZYDIS_MNEMONIC_POP, {rbp});
        a.ret();
    }

    {
        const Label other = a.label();
        const Label jumps = function("jumps");
        a.op(ZYDIS_MNEMONIC_ADD, {rax, rdi});
        a.op(ZYDIS_MNEMONIC_DEC, {rdi});
        a.jump_if(kNotZero, other);
        a.ret();
        function("jumps_other", other);
        a.op(ZYDIS_MNEMONIC_XOR, {rax, imm(0x55)});
        a.jump(jumps);
    }

    a.finish();
    const std::string toml = "raw = true\nfunctions = [\n" + starts + "]\n", unordered = toml + "plain_memory = [\n" + starts + "]\n";
    save(out + "benchmark.bin", a.bytes.data(), a.bytes.size());
    save(out + "benchmark.toml", toml.data(), toml.size());
    save(out + "unordered.toml", unordered.data(), unordered.size());
    save(out + "benchmark_places.h", places.data(), places.size());
    return 0;
}
