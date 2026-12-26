// The smallest title: counts with the kernel's interlocked functions, prints, reads a variable of the kernel, writes through the second view of RAM, and leaves.
#include "legacy/x86/asm.hpp"
#include "legacy/xbox/xbe_builder.hpp"

#include <fstream>

using namespace x86_test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    constexpr uint32_t kSlots = 0x12000, kDbgPrint = kSlots, kInterlockedIncrement = kSlots + 4, kTickCount = kSlots + 8, kReturn = kSlots + 12;
    Asm d(kSlots);
    for (const uint32_t ordinal : {8u, 53u, 156u, 49u}) d.word(0x80000000 | ordinal);
    d.word(0);
    d.label("text");
    d.text("hello %d %s\n");
    d.label("who");
    d.text("xbox");
    d.align(4, 0);
    d.label("count");
    d.word(39);

    Asm a(0x11000);
    a.label("entry");
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, imm(d.at("count"))});
    a.call_slot(kInterlockedIncrement);                                         // fastcall
    a.call("again");
    a.push(d.at("who"));
    a.push(absolute(d.at("count")));
    a.push(d.at("text"));
    a.call_slot(kDbgPrint);                                                     // cdecl
    a.op(ZYDIS_MNEMONIC_ADD, {esp, imm(12)});
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, absolute(kTickCount)});                      // the address of the variable
    a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(ecx)});
    a.op(ZYDIS_MNEMONIC_MOV, {edx, imm(0xF0123450)});                           // the write-combined view
    a.op(ZYDIS_MNEMONIC_MOV, {mem(edx), eax});
    a.push(2);
    a.call_slot(kReturn);
    a.align(16);
    a.label("again");
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, imm(d.at("count"))});
    a.raw({0xFF, 0x25}); a.word(kInterlockedIncrement);                         // jmp dword ptr [slot]
    a.align(16);

    xbox_test::XbeBuilder x;
    x.section(".text", 0x11000, a.finish(), xbox_test::kCode);
    x.section(".data", kSlots, d.finish(), xbox_test::kData, 0x800);
    x.entry = a.at("entry");
    x.imports = kSlots;
    const std::vector<uint8_t> file = x.build();
    std::ofstream out(std::string(argv[1]) + "/guest.xbe", std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    out.close();
    return out ? 0 : 1;
}
