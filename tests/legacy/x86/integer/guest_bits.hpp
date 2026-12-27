// Single bits, in registers and in strings of bits in memory, and the searches.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_bits(Guest& a) {
    // (v, index): the value after bt, bts, btr, btc with a register as index; the bit in ecx
    static constexpr struct { const char* name; int opcode, digit; } kForms[] = {{"bt", 0xA3, 4}, {"bts", 0xAB, 5}, {"btr", 0xB3, 6}, {"btc", 0xBB, 7}};
    for (const auto& form : kForms) {
        a.function(std::string(form.name) + "_register");
        a.argument(eax, 0);
        a.argument(ecx, 1);
        a.raw({0x0F, form.opcode, 0xC8});
        a.set(2, 1);
        a.raw({0x0F, 0xB6, 0xC9});
        a.ret();
        a.function(std::string(form.name) + "_string");         // (p, index): 32-bit index, counted from p in both directions; returns the bit
        a.argument(edx, 0);
        a.argument(ecx, 1);
        a.raw({0x0F, form.opcode, 0x0A});
        a.set(2, 0);
        a.raw({0x0F, 0xB6, 0xC0});
        a.ret();
        a.function(std::string(form.name) + "_string16");       // the same with 16 bits
        a.argument(edx, 0);
        a.argument(ecx, 1);
        a.raw({0x66, 0x0F, form.opcode, 0x0A});
        a.set(2, 0);
        a.raw({0x0F, 0xB6, 0xC0});
        a.ret();
        a.function(std::string(form.name) + "_constant");       // (p): index 35 of an immediate is bit 3 of the word itself
        a.argument(edx, 0);
        a.raw({0x0F, 0xBA, 0x02 | form.digit << 3, 35});
        a.set(2, 0);
        a.raw({0x0F, 0xB6, 0xC0});
        a.ret();
    }
    a.function("scan");                                         // (v): first and last bit in eax and edx, 77 and 78 where there is none; ZF in ecx
    a.argument(ecx, 0);
    a.mov(eax, imm(77));
    a.mov(edx, imm(78));
    a.raw({0x0F, 0xBC, 0xC1});
    a.raw({0x0F, 0xBD, 0xD1});
    a.set(4, 1);
    a.raw({0x0F, 0xB6, 0xC9});
    a.ret();
    a.function("scan16");                                       // of the lower half, into the lower half
    a.argument(ecx, 0);
    a.mov(eax, imm(0xAAAA0000));
    a.raw({0x66, 0x0F, 0xBC, 0xC1});
    a.ret();
}
}  // namespace integer_test
