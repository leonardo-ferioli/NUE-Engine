// The guest of these tests: a function for each word of forms.hpp, and what programs do with vectors, as a compiler or a person writes it.
#include "a64/vector/forms.hpp"
#include "a64_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

namespace {

enum Size : uint32_t { B, H, S, D };
struct Vectors {                                                            // whole registers of 128 bits unless a name says otherwise
    A64Asm& a;
    void three(uint32_t u, uint32_t size, uint32_t op, uint32_t d, uint32_t n, uint32_t m, uint32_t q = 1) { a.word(0x0E200400 | q << 30 | u << 29 | size << 22 | m << 16 | op << 11 | n << 5 | d); }
    void two(uint32_t u, uint32_t size, uint32_t op, uint32_t d, uint32_t n) { a.word(0x4E200800 | u << 29 | size << 22 | op << 12 | n << 5 | d); }
    void mov(uint32_t d, uint32_t n) { three(0, 2, 3, d, n, n); }
    void add(Size size, uint32_t d, uint32_t n, uint32_t m) { three(0, size, 16, d, n, m); }
    void eor(uint32_t d, uint32_t n, uint32_t m) { three(1, 0, 3, d, n, m); }
    // `count` registers in a row from memory and to it: lane by lane (ld2, ld3, ld4) or one after the other (ld1). `on`: 32 for no change of the base, 31 for the length.
    void move(bool load, bool lanes, uint32_t count, Size size, uint32_t t, uint32_t n, uint32_t on = 32, uint32_t q = 1) {
        static constexpr uint32_t kWhole[] = {0, 7, 10, 6, 2}, kLanes[] = {0, 7, 8, 4, 0};
        a.word(0x0C000000 | q << 30 | uint32_t(load) << 22 | (on < 32 ? 1u << 23 | on << 16 : 0) | (lanes ? kLanes : kWhole)[count] << 12 | size << 10 | n << 5 | t);
    }
    void load(uint32_t count, Size size, uint32_t t, uint32_t n, uint32_t on = 32) { move(true, false, count, size, t, n, on); }
    void store(uint32_t count, Size size, uint32_t t, uint32_t n, uint32_t on = 32) { move(false, false, count, size, t, n, on); }
    void aes(uint32_t op, uint32_t d, uint32_t n) { a.word(0x4E280800 | op << 12 | n << 5 | d); }                    // 4 aese, 5 aesd, 6 aesmc, 7 aesimc
    void sha_two(uint32_t op, uint32_t d, uint32_t n) { a.word(0x5E280800 | op << 12 | n << 5 | d); }                // 0 sha1h, 1 sha1su1, 2 sha256su0
    void sha_three(uint32_t op, uint32_t d, uint32_t n, uint32_t m) { a.word(0x5E000000 | m << 16 | op << 12 | n << 5 | d); }        // 0 1 2 sha1c p m, 3 sha1su0, 4 sha256h, 5 h2, 6 su1
};
enum Condition : uint32_t { NE = 1, CS = 2, HI = 8 };

void numbers(A64Asm& a, Vectors v) {
    a.label("dot");                                                         // of x2 singles, a multiple of four, at x0 and x1
    a.word(0x4F000400);                                                     // movi v0.4s, #0
    a.label("dot_loop");
    v.load(1, S, 1, 0, 31);
    v.load(1, S, 2, 1, 31);
    v.three(0, 0, 25, 0, 1, 2);                                             // fmla v0.4s, v1.4s, v2.4s
    a.subs(2, 2, 4);
    a.b_cond("dot_loop", NE);
    v.three(1, 0, 26, 0, 0, 0);                                             // faddp v0.4s, v0.4s, v0.4s
    a.word(0x7E30D800);                                                     // faddp s0, v0.2s
    a.ret();
    a.label("matrix");                                                      // x0 = x1 * x2, columns of four singles
    v.load(4, S, 4, 1);
    v.load(4, S, 16, 2);
    for (uint32_t column = 0; column < 4; ++column) for (uint32_t k = 0; k < 4; ++k)                                 // fmul, then fmla, by lane k
        a.word(0x4F800000 | (k & 1) << 21 | (16 + column) << 16 | (k ? 1u : 9u) << 12 | (k >> 1) << 11 | (4 + k) << 5 | column);
    v.store(4, S, 0, 0);
    a.ret();
}
void bytes(A64Asm& a, Vectors v) {
    a.label("swap_colours");                                                // x1 times 16 pixels at x0: red and blue change places
    v.move(true, true, 4, B, 0, 0);
    v.mov(4, 0);
    v.mov(0, 2);
    v.mov(2, 4);
    v.move(false, true, 4, B, 0, 0, 31);
    a.subs(1, 1, 1);
    a.b_cond("swap_colours", NE);
    a.ret();
    a.label("grey");                                                        // x2 times 8 pixels of three bytes at x1 to one byte each at x0
    a.word(0x0F02E5A3);                                                     // movi v3.8b, #77
    a.word(0x0F04E6C4);                                                     // movi v4.8b, #150
    a.word(0x0F00E7A5);                                                     // movi v5.8b, #29
    a.label("grey_loop");
    v.move(true, true, 3, B, 0, 1, 31, 0);
    a.word(0x2E23C006);                                                     // umull v6.8h, v0.8b, v3.8b
    a.word(0x2E248026);                                                     // umlal v6.8h, v1.8b, v4.8b
    a.word(0x2E258046);                                                     // umlal v6.8h, v2.8b, v5.8b
    a.word(0x0F0884C7);                                                     // shrn v7.8b, v6.8h, #8
    v.move(false, false, 1, B, 7, 0, 31, 0);
    a.subs(2, 2, 1);
    a.b_cond("grey_loop", NE);
    a.ret();
    a.label("tables");                                                      // 16 numbers at x1, looked up in one to four registers at x0: four results at x2
    v.load(4, B, 4, 0);
    v.load(1, B, 0, 1);
    for (uint32_t k = 0; k < 4; ++k) a.word(0x4E000000 | k << 13 | 4 << 5 | (16 + k));                               // tbl v16.16b, {v4.16b ...}, v0.16b
    v.store(4, B, 16, 2);
    a.ret();
    a.label("find");                                                        // memchr of w1 in x2 bytes at x0; reads whole vectors
    a.word(0x4E010C21);                                                     // dup v1.16b, w1
    a.label("find_loop");
    a.cbz(2, "find_nothing");
    v.load(1, B, 0, 0, 31);
    v.three(1, B, 17, 2, 0, 1);                                             // cmeq v2.16b, v0.16b, v1.16b
    a.word(0x0F0C8443);                                                     // shrn v3.8b, v2.8h, #4: four bits for each byte
    a.word(0x9E660063);                                                     // fmov x3, d3
    a.cbnz(3, "find_something");
    a.subs(2, 2, 16);
    a.b_cond("find_loop", HI);
    a.label("find_nothing");
    a.movz(0, 0);
    a.ret();
    a.label("find_something");
    a.word(0xDAC00063);                                                     // rbit x3, x3
    a.word(0xDAC01063);                                                     // clz x3, x3
    a.word(0xD342FC63);                                                     // lsr x3, x3, #2
    a.cmp(3, 2);
    a.b_cond("find_nothing", CS);
    a.sub(0, 0, 16);
    a.add_reg(0, 0, 3);
    a.ret();
    a.label("over_the_stack");                                              // 64 bytes at x0 to x1, taken apart in memory below the stack pointer. Gives back how far that has moved
    v.load(4, B, 0, 0);
    a.add(3, 31, 0);
    a.sub(31, 31, 64);
    v.move(false, true, 4, B, 0, 31);
    v.load(4, B, 4, 31, 31);
    v.store(4, B, 4, 1);
    a.add(0, 31, 0);
    a.sub_reg(0, 0, 3);
    a.ret();
}
void ciphers(A64Asm& a, Vectors v) {
    a.label("aes_encrypt");                                                 // the block at x0 with the eleven keys at x1
    v.load(1, B, 0, 0);
    a.movz(2, 9);
    a.label("aes_encrypt_loop");
    v.load(1, B, 1, 1, 31);
    v.aes(4, 0, 1);
    v.aes(6, 0, 0);
    a.subs(2, 2, 1);
    a.b_cond("aes_encrypt_loop", NE);
    v.load(2, B, 1, 1);
    v.aes(4, 0, 1);
    v.eor(0, 0, 2);
    v.store(1, B, 0, 0);
    a.ret();
    a.label("aes_decrypt");                                                 // the same keys backwards: x1 is the last one, x2 the way to the one before it
    v.load(1, B, 0, 0);
    v.load(1, B, 1, 1, 2);
    a.movz(3, 9);
    a.label("aes_decrypt_loop");
    v.aes(5, 0, 1);
    v.aes(7, 0, 0);
    v.load(1, B, 1, 1, 2);
    v.aes(7, 1, 1);
    a.subs(3, 3, 1);
    a.b_cond("aes_decrypt_loop", NE);
    v.aes(5, 0, 1);
    v.load(1, B, 1, 1);
    v.eor(0, 0, 1);
    v.store(1, B, 0, 0);
    a.ret();
    a.label("sha256");                                                      // one block at x1 into the state at x0, with the constants at x2
    v.load(2, S, 0, 0);
    v.mov(2, 0);
    v.mov(3, 1);
    v.load(4, B, 4, 1);
    for (uint32_t k = 4; k < 8; ++k) v.two(1, B, 0, k, k);                  // rev32 v4.16b, v4.16b
    for (uint32_t k = 0; k < 16; ++k) {
        const uint32_t w0 = 4 + k % 4, w1 = 4 + (k + 1) % 4, w2 = 4 + (k + 2) % 4, w3 = 4 + (k + 3) % 4;
        v.load(1, S, 16, 2, 31);
        v.add(S, 17, w0, 16);
        v.mov(18, 0);
        v.sha_three(4, 0, 1, 17);
        v.sha_three(5, 1, 18, 17);
        if (k >= 12) continue;
        v.sha_two(2, w0, w1);
        v.sha_three(6, w0, w2, w3);
    }
    v.add(S, 0, 0, 2);
    v.add(S, 1, 1, 3);
    v.store(2, S, 0, 0);
    a.ret();
    a.label("sha1");                                                        // the same; four constants, each for twenty rounds
    v.load(1, S, 0, 0);
    a.word(0xBD401001);                                                     // ldr s1, [x0, #16]
    v.mov(2, 0);
    v.mov(3, 1);
    v.load(4, B, 4, 1);
    for (uint32_t k = 4; k < 8; ++k) v.two(1, B, 0, k, k);
    for (uint32_t k = 0; k < 20; ++k) {
        const uint32_t w0 = 4 + k % 4, w1 = 4 + (k + 1) % 4, w2 = 4 + (k + 2) % 4, w3 = 4 + (k + 3) % 4;
        if (k % 5 == 0) a.word(0x4DDFC850);                                 // ld1r {v16.4s}, [x2], #4
        v.add(S, 17, w0, 16);
        v.sha_two(0, 18, 0);
        static constexpr uint32_t kKind[] = {0, 1, 2, 1};                   // choose, parity, majority, parity
        v.sha_three(kKind[k / 5], 0, 1, 17);
        v.mov(1, 18);
        if (k >= 16) continue;
        v.sha_three(3, w0, w1, w2);
        v.sha_two(1, w0, w3);
    }
    v.add(S, 0, 0, 2);
    v.add(S, 1, 1, 3);
    v.store(1, S, 0, 0);
    a.word(0xBD001001);                                                     // str s1, [x0, #16]
    a.ret();
}

void put(std::vector<uint8_t>& to, uint32_t word) { for (uint32_t i = 0; i < 4; ++i) to.push_back(uint8_t(word >> (8 * i))); }

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Program p;
    p.name = "guest";
    p.isa = Isa::A64;
    p.relocatable = true;
    p.id = {6, 4, 16};
    std::vector<uint8_t> text(vector_test::kFirst);
    for (const uint32_t word : vector_test::words().here) {
        p.functions.push_back({text.size(), 8, "", false});
        put(text, word);
        put(text, vector_test::kRet);
    }
    std::printf("%zu words, %zu more that the table of instructions has no row for\n", vector_test::words().here.size(), vector_test::words().without_row.size());
    text.resize(vector_test::hand_begins());
    A64Asm a(vector_test::hand_begins());
    numbers(a, {a});
    bytes(a, {a});
    ciphers(a, {a});
    a.label("end");
    const std::vector<uint8_t> hand = a.finish();
    text.insert(text.end(), hand.begin(), hand.end());
    for (const char* name : {"dot", "matrix", "swap_colours", "grey", "tables", "find", "over_the_stack", "aes_encrypt", "aes_decrypt", "sha256", "sha1"}) p.functions.push_back({a.offset(name), 0, name, false});
    p.functions.push_back({a.offset("end"), 4, "end", false});                                      // where the last of them stops
    put(text, vector_test::kRet);
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.size = (text.size() + 0xFFF) & ~size_t(0xFFF);
    s.bytes = std::move(text);
    p.segments.push_back(std::move(s));
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
