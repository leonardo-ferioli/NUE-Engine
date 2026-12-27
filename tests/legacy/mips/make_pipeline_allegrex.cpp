// The guest of test_pipeline_allegrex: a module that can be loaded anywhere, as the PSP's are: code and data in sections of their own, whose addresses the code holds in halves that a loader changes. Checkpoints, no
// checked returns, and imports.
#include "mips/pipeline_parts.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    basics(a);
    delay_slots(a);
    division(a, true);
    unaligned(a, false);
    calls_to_the_host(a);
    linked(a);
    traps(a);

    // Addresses of the other section: %hi and %lo in an instruction each. The relocations are written by hand, because the assembler only knows its own labels.
    struct Half { uint32_t offset; RelocationType type; uint32_t target; };
    std::vector<Half> halves;
    const auto half = [&](RelocationType type, uint32_t target) { halves.push_back({a.here() - a.begin(), type, target}); };
    constexpr uint32_t kData = 0x00030000;                               // where the data section is linked. Its word at 0x9000 has a low half that is negative
    constexpr uint32_t kFar = 0x9000;
    a.function("data_word");                                             // int data_word() { return far_word; }
    half(RelocationType::high16, kFar);
    a.lui(t0, (kData + kFar + 0x8000) >> 16);
    half(RelocationType::low16, kFar);
    a.lw(v0, int32_t(kFar), t0);
    a.jr(ra);
    a.nop();
    a.function("data_address");                                          // int* data_address() { return &far_word; }
    half(RelocationType::high16, kFar);
    a.lui(t0, (kData + kFar + 0x8000) >> 16);
    half(RelocationType::low16, kFar);
    a.addiu(v0, t0, int32_t(kFar));
    a.jr(ra);
    a.nop();
    a.function("store_data_word");                                       // void store_data_word(int v) { far_word = v; }
    half(RelocationType::high16, kFar);
    a.lui(t0, (kData + kFar + 0x8000) >> 16);
    half(RelocationType::low16, kFar);
    a.sw(a0, int32_t(kFar), t0);
    a.jr(ra);
    a.nop();
    // The address of a function, through a register
    {
        auto target = a.label();
        a.function("answer");
        a.bind(target);
        a.jr(ra);
        a.addiu(v0, zero, 42);
        a.function("through_pointer");
        a.addiu(sp, sp, -16);
        a.sw(ra, 12, sp);
        a.la(t9, target);
        a.jalr(t9);
        a.nop();
        a.lw(ra, 12, sp);
        a.jr(ra);
        a.addiu(sp, sp, 16);
    }
    // Eight arguments in registers go to the host as they came
    const uint32_t stub = a.function("import_stub");
    a.jr(ra);
    a.syscall(0x3F);
    a.function("asks_the_system");
    a.addiu(sp, sp, -16);
    a.sw(ra, 12, sp);
    a.jal(stub);
    a.nop();
    a.lw(ra, 12, sp);
    a.addiu(v0, v0, 1);
    a.jr(ra);
    a.addiu(sp, sp, 16);
    // movz, movn, a likely branch on 32 bits
    a.function("choose");                                                // int choose(int c, int a, int b) { return c ? a : b; }
    a.move(v0, a2);
    a.jr(ra);
    a.movn(v0, a1, a0);
    a.function("choose_other");                                          // !c ? a : b
    a.move(v0, a2);
    a.jr(ra);
    a.movz(v0, a1, a0);
    // A loop to be interrupted by a thread switch
    {
        auto loop = a.label();
        a.function("spin");
        a.bind(loop);
        a.addiu(a0, a0, -1);
        a.bnel(a0, zero, loop);
        a.addiu(v0, v0, 1);
        a.jr(ra);
        a.nop();
    }

    Program p = a.program(Profile::allegrex, "pipeline_allegrex");
    p.sections[0].relocatable = true;
    ProgramSection data;
    data.name = ".data";
    data.address = kData;
    data.bytes.assign(0xA000, 0);
    for (int k = 0; k < 4; ++k) data.bytes[kFar + size_t(k)] = uint8_t(0x12345678u >> (8 * k));
    data.size = uint32_t(data.bytes.size());
    data.writable = data.relocatable = true;
    p.sections.push_back(data);
    for (const Half& h : halves) p.relocations.push_back({0, h.offset, h.type, 1, h.target});
    p.imports.push_back({"sceTest", "", 0x12345678, stub});
    return write_guest(argv[1], "pipeline_allegrex", p, "prefix = \"psp_\"\ncheckpoints = true\nfiles = 3");
}
