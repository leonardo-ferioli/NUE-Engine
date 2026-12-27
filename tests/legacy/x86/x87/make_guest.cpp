// A guest of x87 code: what compilers make of expressions, compares and casts, what the C library of the time does with the unit, every form of the arithmetic, and one
// use of each of the other instructions. Register forms are written as bytes: that DC E0+i is fsubr is part of what is tested.
#include "layout.hpp"
#include "legacy/x86/asm.hpp"
#include "nue_legacy/x86/program.hpp"

#include <cstdio>
#include <utility>

using namespace x86_test;
using namespace x87_guest;

namespace {

Asm a(kCode);
std::vector<std::string> names;

void begin(const char* name) { a.align(16); a.label(name); names.push_back(name); }
void at(int opcode, int digit, uint32_t address) { a.raw({opcode, digit << 3 | 5}); a.word(address); }                    // opcode /digit [address]
void on_stack(int opcode, int digit, int offset) { a.raw({opcode, 0x44 | digit << 3, 0x24, offset}); }                     // opcode /digit [esp + offset]
void at_ecx(int opcode, int digit, int offset = 0) { a.raw({opcode, 0x41 | digit << 3, offset}); }                         // opcode /digit [ecx + offset]
void test_ah(int mask) { a.raw({0xF6, 0xC4, mask}); }
void fnstsw_ax() { a.raw({0xDF, 0xE0}); }
void load_7_2() { at(0xD9, 0, kTwo); at(0xD9, 0, kSeven); }                                                                 // st0 = 7, st1 = 2

void expressions() {
    begin("expression");                                                    // float expression(float a, float b, float c, float d): (a + b) * (c + d)
    on_stack(0xD9, 0, 4); on_stack(0xD8, 0, 8);
    on_stack(0xD9, 0, 12); on_stack(0xD8, 0, 16);
    a.raw({0xDE, 0xC9});
    a.ret();

    begin("same_as_stored");                                                // int same_as_stored(float a, float b): a * b against its own copy in memory
    on_stack(0xD9, 0, 4); on_stack(0xD8, 1, 8);
    at(0xD9, 2, kTemporary);
    at(0xD8, 3, kTemporary);
    fnstsw_ax();
    a.op(ZYDIS_MNEMONIC_XOR, {ecx, ecx});
    test_ah(0x40);
    a.raw({0x0F, 0x95, 0xC1});                                              // setnz cl
    a.op(ZYDIS_MNEMONIC_MOV, {eax, ecx});
    a.ret();

    begin("set_control");                                                   // void set_control(uint32_t word)
    on_stack(0xD9, 5, 4);
    a.ret();

    begin("copy64");                                                        // void copy64(from, to): the eight bytes of a structure
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(esp, 4)});
    at_ecx(0xDF, 5);
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(esp, 8)});
    at_ecx(0xDF, 7);
    a.ret();
}

// int order(double a, double b): 1 a < b, 2 equal, 4 a > b, 8 unordered, each found with the test and the jump that compilers use for it.
void orders() {
    begin("order");
    const auto one = [](int mask, int condition, int bit, const char* skip) {
        on_stack(0xDD, 0, 8);                                               // a push stands above the arguments
        on_stack(0xDC, 3, 16);
        fnstsw_ax();
        test_ah(mask);
        a.jcc(condition, skip);
        a.op(ZYDIS_MNEMONIC_OR, {ebx, imm(uint32_t(bit))});
        a.label(skip);
    };
    a.push(ebx);
    a.op(ZYDIS_MNEMONIC_XOR, {ebx, ebx});
    one(0x05, 0xA, 1, "order_1");                                           // C0 without C2: jp skips when both or neither
    one(0x44, 0xA, 2, "order_2");
    one(0x41, 0x5, 4, "order_3");                                           // neither C0 nor C3
    on_stack(0xDD, 0, 8);                                                   // is a a number, is b
    a.raw({0xD9, 0xC0, 0xDA, 0xE9});                                        // fld st0; fucompp
    fnstsw_ax();
    test_ah(0x44);
    a.jcc(0xA, "order_nan");
    on_stack(0xDD, 0, 16);
    a.raw({0xDD, 0xE0});                                                    // fucom st0
    fnstsw_ax();
    a.raw({0xDD, 0xD8});
    test_ah(0x44);
    a.jcc(0xB, "order_end");                                                // jnp: equal to itself
    a.label("order_nan");
    a.op(ZYDIS_MNEMONIC_OR, {ebx, imm(8)});
    a.label("order_end");
    a.op(ZYDIS_MNEMONIC_MOV, {eax, ebx});
    a.op(ZYDIS_MNEMONIC_POP, {ebx});
    a.ret();

    begin("order_sahf");                                                    // the same with one compare: the status word becomes the flags of an unsigned compare
    on_stack(0xDD, 0, 4); on_stack(0xDC, 3, 12);
    fnstsw_ax();
    a.raw({0x9E});                                                          // sahf
    for (const auto& [condition, result] : {std::pair{0xA, 8}, std::pair{0x7, 4}, std::pair{0x4, 2}}) {      // jp, ja, jz
        a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(uint32_t(result))});
        a.jcc(condition, "order_sahf_end");
    }
    a.op(ZYDIS_MNEMONIC_MOV, {eax, imm(1)});
    a.label("order_sahf_end");
    a.ret();

    begin("order_flags");                                                   // the same through fcomi; and fcmovcc: *(double*)out = the smaller one
    on_stack(0xDD, 0, 12); on_stack(0xDD, 0, 4);
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    a.op(ZYDIS_MNEMONIC_XOR, {ecx, ecx});
    a.raw({0xDB, 0xF1});                                                    // fcomi st0, st1
    a.raw({0x0F, 0x92, 0xC0, 0x0F, 0x94, 0xC4, 0x0F, 0x97, 0xC1, 0x0F, 0x9A, 0xC5});      // setb al, setz ah, seta cl, setp ch
    a.raw({0xDB, 0xD1});                                                    // fcmovnbe st0, st1
    at(0xDD, 3, kTemporary);
    a.raw({0xDF, 0xE8});                                                    // fucomip st0, st0
    a.raw({0x8D, 0x04, 0x48});                                              // lea eax, [eax + ecx * 2]: bits 0 b, 1 a, 8 z, 9 p
    a.ret();
}

void casts() {
    begin("ftol");                                                          // the C library's: st0 cut off to edx:eax, with the control word changed twice
    a.push(ebp);
    a.op(ZYDIS_MNEMONIC_MOV, {ebp, esp});
    a.op(ZYDIS_MNEMONIC_ADD, {esp, imm(uint32_t(-12))});
    a.raw({0x9B, 0xD9, 0x7D, 0xFE});                                        // wait; fnstcw [ebp - 2]
    a.raw({0x9B, 0x66, 0x8B, 0x45, 0xFE});                                  // wait; mov ax, [ebp - 2]
    a.raw({0x80, 0xCC, 0x0C});                                              // or ah, 0Ch
    a.raw({0x66, 0x89, 0x45, 0xFC});
    a.raw({0xD9, 0x6D, 0xFC, 0xDF, 0x7D, 0xF4, 0xD9, 0x6D, 0xFE});          // fldcw [ebp - 4]; fistp qword [ebp - 12]; fldcw [ebp - 2]
    a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(ebp, -12)});
    a.op(ZYDIS_MNEMONIC_MOV, {edx, mem(ebp, -8)});
    a.op(ZYDIS_MNEMONIC_LEAVE);
    a.ret();
    begin("cast");                                                          // int64_t cast(double)
    on_stack(0xDD, 0, 4);
    a.call("ftol");
    a.ret();
    begin("round_near");                                                    // int round_near(double): fistp as it is
    on_stack(0xDD, 0, 4);
    at(0xDB, 3, kTemporary);
    a.op(ZYDIS_MNEMONIC_MOV, {eax, absolute(kTemporary)});
    a.ret();
}

void library() {
    begin("modulo");                                                        // double modulo(double a, double b)
    on_stack(0xDD, 0, 12); on_stack(0xDD, 0, 4);
    a.label("modulo_again");
    a.raw({0xD9, 0xF8});
    fnstsw_ax();
    test_ah(4);
    a.jcc(5, "modulo_again");
    a.raw({0xDD, 0xD9});                                                    // fstp st1
    a.ret();

    begin("power_core");                                                    // takes y in st1 and x in st0, leaves x^y: what _CIpow does between its checks
    a.raw({0xD9, 0xF1, 0xD9, 0xC0, 0xD9, 0xFC, 0xDC, 0xE9, 0xD9, 0xC9});    // fyl2x; fld st0; frndint; fsub st1, st0; fxch
    a.raw({0xD9, 0xF0, 0xD9, 0xE8, 0xDE, 0xC1, 0xD9, 0xFD, 0xDD, 0xD9});    // f2xm1; fld1; faddp; fscale; fstp st1
    a.ret();
    begin("power");                                                         // double power(double x, double y)
    on_stack(0xDD, 0, 12); on_stack(0xDD, 0, 4);
    a.call("power_core");
    a.ret();

    begin("polar");                                                         // void polar(double angle): out = cos, sin, tan, atan2(sin, cos)
    on_stack(0xDD, 0, 4);
    a.raw({0xD9, 0xFB});                                                    // fsincos
    at(0xDD, 2, kMisc); a.raw({0xD9, 0xC9}); at(0xDD, 2, kMisc + 8); a.raw({0xD9, 0xC9});
    a.raw({0xD9, 0xF3});                                                    // fpatan
    at(0xDD, 3, kMisc + 24);
    on_stack(0xDD, 0, 4);
    a.raw({0xD9, 0xF2, 0xDD, 0xD8});                                        // fptan; fstp st0
    at(0xDD, 3, kMisc + 16);
    on_stack(0xDD, 0, 4); a.raw({0xD9, 0xFE}); at(0xDD, 3, kMisc + 32);
    on_stack(0xDD, 0, 4); a.raw({0xD9, 0xFF}); at(0xDD, 3, kMisc + 40);
    a.ret();
}

// 7 rows of 6 operations: D8 st, DC st, DE st (pops), D8 m32, DC m64, DA m32int, DE m16int. Each leaves st0 and st1 as two doubles.
void forms() {
    begin("forms");
    uint32_t out = kForms;
    const auto leave = [&](int values) { for (int n = 0; n < values; ++n) at(0xDD, 3, out + 8 * uint32_t(n)); out += 16; };
    for (const int opcode : {0xD8, 0xDC, 0xDE}) for (const Operation& o : kOperations) { load_7_2(); a.raw({opcode, 0xC1 | o.digit << 3}); leave(opcode == 0xDE ? 1 : 2); }
    const struct { int opcode; uint32_t address; } memory[] = {{0xD8, kF32}, {0xDC, kF64}, {0xDA, kI32}, {0xDE, kI16}};
    for (const auto& m : memory) for (const Operation& o : kOperations) { load_7_2(); at(m.opcode, o.digit, m.address); leave(2); }
    a.ret();
}

// Each compare of st0 = 7 with st1 = 2 or with 3 in memory leaves its status word.
void compares() {
    begin("compares");
    uint32_t out = kCompares;
    const auto row = [&](const auto& code) { a.raw({0xDB, 0xE3}); load_7_2(); code(); at(0xDD, 7, out); out += 2; };      // fninit; ...; fnstsw [out]
    row([] { a.raw({0xD8, 0xD1}); });                                       // fcom
    row([] { a.raw({0xD8, 0xD9}); });                                       // fcomp
    row([] { a.raw({0xDE, 0xD9}); });                                       // fcompp
    row([] { a.raw({0xDD, 0xE1}); });                                       // fucom
    row([] { a.raw({0xDD, 0xE9}); });                                       // fucomp
    row([] { a.raw({0xDA, 0xE9}); });                                       // fucompp
    row([] { at(0xD8, 2, kF32); });
    row([] { at(0xD8, 3, kF32); });
    row([] { at(0xDC, 2, kF64); });
    row([] { at(0xDC, 3, kF64); });
    row([] { at(0xDA, 2, kI32); });
    row([] { at(0xDA, 3, kI32); });
    row([] { at(0xDE, 2, kI16); });
    row([] { at(0xDE, 3, kI16); });
    row([] { a.raw({0xD9, 0xE0, 0xD9, 0xE4}); });                          // fchs; ftst
    row([] { a.raw({0xD9, 0xE0, 0xD9, 0xE5}); });                          // fchs; fxam
    row([] { a.raw({0xD9, 0xC9, 0xD8, 0xD1}); });                          // fxch; fcom: the other way round
    row([] { a.raw({0xDF, 0xF1}); });                                       // fcomip
    row([] { a.raw({0xDF, 0xE9}); });                                       // fucomip
    row([] { a.raw({0xDB, 0xE9}); });                                       // fucomi
    a.raw({0xDB, 0xE3});
    a.ret();
}

// Everything else once. Doubles go to kMisc + 8 n.
void rest() {
    begin("rest");
    uint32_t out = kMisc;
    const auto keep = [&] { at(0xDD, 3, out); out += 8; };
    const auto skip = [&](uint32_t bytes) { out += bytes; };
    for (int k = 0; k < 7; ++k) { a.raw({0xD9, 0xE8 + k}); keep(); }        // 0-6: fld1 fldl2t fldl2e fldpi fldlg2 fldln2 fldz
    at(0xD9, 0, kSeven); a.raw({0xD9, 0xE0, 0xD9, 0xE1, 0xD9, 0xFA}); keep();                                 // 7: fchs fabs fsqrt
    at(0xD9, 0, kSeven); a.raw({0xD9, 0xF4}); keep(); keep();              // 8, 9: fxtract: 1.75, 2
    load_7_2(); a.raw({0xD9, 0xF5}); keep(); a.raw({0xDD, 0xD8});           // 10: fprem1: -1
    at(0xD9, 0, kTwo); a.raw({0xD9, 0xE8, 0xD9, 0xF9}); keep();            // 11: fyl2xp1: 2 * log2(1 + 1)
    at(0xDF, 0, kI16); keep();                                              // 12: fild m16
    at(0xDB, 0, kI32); at(0xDF, 2, out); at(0xDB, 2, out + 4); a.raw({0xDD, 0xD8}); skip(8);                 // 13: fist m16, fist m32
    at(0xDB, 0, kI32); at(0xDF, 3, out); skip(8);                          // 14: fistp m16
    a.raw({0xD9, 0xEB}); at(0xDB, 7, out); at(0xDB, 5, out); skip(16); keep();                               // 15, 16: fstp m80, and 17: fld m80
    at(0xD9, 0, kSeven); at(0xDF, 6, out); at(0xDF, 4, out); skip(16); keep();                               // 18, 19: fbstp, and 20: fbld
    load_7_2(); a.raw({0xDD, 0xC1, 0xD9, 0xF7, 0xD9, 0xF6}); at(0xD9, 6, kImages); keep();                   // 21: ffree st1; fincstp; fdecstp; fnstenv, whose tags run.cpp reads
    load_7_2(); a.raw({0xDD, 0xD1}); keep(); keep();                       // 22, 23: fst st1
    a.raw({0xD9, 0xE8}); a.raw({0xDF, 0xC0}); a.raw({0xD9, 0xD0, 0xDB, 0xE0, 0xDB, 0xE1, 0xDB, 0xE4});       // fld1; ffreep; fnop and the three that a 287 had
    a.raw({0xDB, 0xE2, 0x9B});                                              // fnclex; fwait
    load_7_2(); a.raw({0x0F, 0x77}); at(0xDD, 7, out); skip(8);            // 24: emms, and the status word
    a.raw({0xDB, 0xE3});
    a.raw({0x0F, 0xAE}); a.raw({3 << 3 | 5}); a.word(out);                  // 25: stmxcsr
    a.raw({0x0F, 0xAE}); a.raw({2 << 3 | 5}); a.word(out); skip(8);         // ldmxcsr
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    for (int k = 0; k < 4; ++k) { load_7_2(); a.op(ZYDIS_MNEMONIC_TEST, {eax, eax}); a.raw({0xDA, 0xC1 | k << 3}); keep(); a.raw({0xDD, 0xD8}); }      // 26-29: fcmovb e be u with ZF and PF
    for (int k = 0; k < 4; ++k) { load_7_2(); a.op(ZYDIS_MNEMONIC_TEST, {eax, eax}); a.raw({0xDB, 0xC1 | k << 3}); keep(); a.raw({0xDD, 0xD8}); }      // 30-33: their negations
    a.ret();
}

void images() {
    begin("images");                                                        // void images(): the state goes to memory and back in every form
    a.raw({0xDB, 0xE3});
    at(0xD9, 5, kControlUp);
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, imm(kImages)});
    const auto clear = [] { a.raw({0xDB, 0xE3, 0xD9, 0xE8, 0xD9, 0xE8, 0xD9, 0xE8}); };      // fninit; fld1; fld1; fld1
    load_7_2();
    at_ecx(0xD9, 6); clear(); a.raw({0xDB, 0xE3}); load_7_2(); at_ecx(0xD9, 4);             // fnstenv, fldenv
    a.raw({0xDD, 0x71, 0x20}); clear(); a.raw({0xDD, 0x61, 0x20});                          // fnsave, frstor
    a.raw({0x66}); at_ecx(0xD9, 6, 0x00); a.raw({0x66}); at_ecx(0xD9, 4, 0x00);             // the 16-bit forms
    a.raw({0x66, 0xDD, 0xB1}); a.word(0x90); clear(); a.raw({0x66, 0xDD, 0xA1}); a.word(0x90);
    a.raw({0x0F, 0xAE, 0x81}); a.word(0x100); clear(); a.raw({0x0F, 0xAE, 0x89}); a.word(0x100);      // fxsave, fxrstor
    at(0xDD, 3, kMisc); at(0xDD, 3, kMisc + 8);
    at(0xD9, 7, kMisc + 16); at(0xDD, 7, kMisc + 18);                       // fnstcw, fnstsw
    a.raw({0xDB, 0xE3});
    a.ret();
}

// Every encoding of D8 to DF that the processor has, with and without the prefix for 16 bits: that the tool translates it, and that a compiler takes what it writes.
// Run once from end to end; what it computes is of no interest.
int every() {
    begin("every");
    ZydisDecoder decoder;
    ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LEGACY_32, ZYDIS_STACK_WIDTH_32);
    int count = 0;
    for (const bool half : {false, true}) {
        for (int opcode = 0xD8; opcode <= 0xDF; ++opcode) {
            for (int form = 0; form < 72; ++form) {                         // 8 with memory, 64 with registers
                const int modrm = form < 8 ? form << 3 | 5 : 0xC0 + form - 8;
                std::vector<uint8_t> bytes;
                if (half) bytes.push_back(0x66);
                bytes.push_back(uint8_t(opcode));
                bytes.push_back(uint8_t(modrm));
                for (int n = 0; form < 8 && n < 4; ++n) bytes.push_back(uint8_t((kImages + 0x400) >> 8 * n));
                ZydisDecodedInstruction d;
                ZydisDecodedOperand operands[ZYDIS_MAX_OPERAND_COUNT];
                if (ZYAN_FAILED(ZydisDecoderDecodeFull(&decoder, bytes.data(), bytes.size(), &d, operands)) || d.length != bytes.size()) continue;
                if (d.mnemonic == ZYDIS_MNEMONIC_FISTTP) continue;          // SSE3
                a.out.insert(a.out.end(), bytes.begin(), bytes.end());
                ++count;
            }
        }
    }
    a.raw({0xDB, 0xE3});
    a.ret();
    return count;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    nue::legacy::x86::Program p;
    p.name = "guest";
    expressions();
    orders();
    casts();
    library();
    forms();
    compares();
    rest();
    images();
    const int encodings = every();
    std::printf("%d encodings\n", encodings);
    if (encodings < 800) return 1;
    a.align(16);
    a.label("main");
    for (const std::string& name : names) a.call(name);                      // so that they are found; never run
    a.ret();
    p.entry = a.at("main");
    p.sections.push_back({".text", a.base, uint32_t(a.finish().size()), true, false, a.out});
    std::vector<uint8_t> data(0x34);
    const auto put = [&](uint32_t address, const void* v, size_t bytes) { std::memcpy(&data[address - kData], v, bytes); };
    const float three = 3, two = 2, seven = 7;
    const double three_double = 3;
    const int32_t three_int = 3;
    const uint16_t control24 = 0x007F, control_up = 0x0A7F;
    put(kF32, &three, 4); put(kF64, &three_double, 8); put(kI32, &three_int, 4); put(kI16, &three_int, 2);
    put(kTwo, &two, 4); put(kSeven, &seven, 4);
    put(kControl24, &control24, 2); put(kControlUp, &control_up, 2);
    p.sections.push_back({".data", kData, kDataBytes, false, true, data});
    std::string error;
    if (!save(p, std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* file = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!file) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(file, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(file);
    return 0;
}
