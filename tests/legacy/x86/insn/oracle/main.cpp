#include "oracle.hpp"

// The compiler writes calls of these for copies of structures.
extern "C" [[gnu::used]] void* memcpy(void* to, const void* from, size_t n) {
    void* const begin = to;
    __asm__ __volatile__("rep movsb" : "+D"(to), "+S"(from), "+c"(n) : : "memory");
    return begin;
}
extern "C" [[gnu::used]] void* memset(void* to, int v, size_t n) {
    void* const begin = to;
    __asm__ __volatile__("rep stosb" : "+D"(to), "+c"(n) : "a"(v) : "memory");
    return begin;
}

namespace oracle {
namespace {

uint8_t pristine[kWindowBytes], before[kWindowBytes];
void copy_window(void* to, const void* from) {
    uint32_t n = kWindowBytes / 4;
    __asm__ __volatile__("rep movsl" : "+D"(to), "+S"(from), "+c"(n) : : "memory");
}

struct Output {
    uint32_t words[0x10000];
    uint32_t used = 0;
    bool good = true;
    void flush() { good = good && write(words, 4 * used); used = 0; }
    uint32_t* room(uint32_t n) { if (used + n > sizeof(words) / 4) flush(); return words + used; }
} output;

// What differs, word by word: where and what. The window is looked at in larger pieces first.
uint32_t changes(const uint32_t* was, const uint32_t* is, uint32_t count, uint32_t* to) {
    uint32_t n = 0;
    for (uint32_t at = 0; at < count; at += 16) {
        uint32_t any = 0;
        for (uint32_t k = 0; k < 16 && at + k < count; ++k) any |= was[at + k] ^ is[at + k];
        if (!any) continue;
        for (uint32_t k = at; k < at + 16 && k < count; ++k) if (was[k] != is[k]) { to[2 * n] = k; to[2 * n + 1] = is[k]; ++n; }
    }
    return n;
}

// Pointers and opcode of the last instruction, and fields nobody defined: as they went in.
void tidy(State& out, const State& in) {
    const auto keep = [&](uint32_t from, uint32_t to) { for (uint32_t n = from; n < to; ++n) out.fx[n] = in.fx[n]; };
    keep(5, 0x18);
    keep(0x1C, 0x20);
    for (uint32_t n = 0; n < 8; ++n) keep(kFxRegisters + 16 * n + 10, kFxRegisters + 16 * n + 16);
    keep(kFxEnd, 512);
}

void answer(const Case& c, uint32_t run) {
    static State in;                                                    // static: aligned, whatever the stack is
    uint8_t* const window = reinterpret_cast<uint8_t*>(kWindow);
    copy_window(before, pristine);
    make_input(c, run, in, before);
    copy_window(window, before);
    Board& b = board();
    b.state = in;
    b.target = c.address;
    if (c.fs && !kHasFs) b.state.vector = kNotRun;
    else enter();
    tidy(b.state, in);
    uint32_t* const to = output.room(1 + 2 * (sizeof(State) / 4 + 0x1000));
    const uint32_t registers = changes(reinterpret_cast<const uint32_t*>(&in), reinterpret_cast<const uint32_t*>(&b.state), sizeof(State) / 4, to + 1);
    const bool lost = b.state.vector != kNoFault && !kKeepsStack;
    const uint32_t memory = lost ? 0 : changes(reinterpret_cast<const uint32_t*>(before), reinterpret_cast<const uint32_t*>(window), kWindowBytes / 4, to + 1 + 2 * registers);
    if (memory > 0x1000) { print("oracle: a case that writes everywhere\n"); stop(3); }
    to[0] = registers | (lost ? kMemoryUnknown : memory) << 16;
    output.used += 1 + 2 * (registers + memory);
}

void print_hex(uint32_t v) {
    char text[9] = {};
    for (uint32_t n = 0; n < 8; ++n) text[n] = "0123456789ABCDEF"[v >> (28 - 4 * n) & 15];
    print(text);
}

}  // namespace

void lost(uint32_t eip) {
    print("oracle: a fault at ");
    print_hex(eip);
    print(", in or after the case at ");
    print_hex(board().target);
    print("\n");
    stop(3);
}

int run(const char* vectors, const char* answers) {
    uint32_t bytes = 0;
    const uint8_t* const file = load(vectors, bytes);
    const Header* const h = reinterpret_cast<const Header*>(file);
    if (!file || bytes < sizeof(Header) || h->magic != kVectorsMagic || h->version != kVersion) { print("oracle: no vectors there\n"); return 2; }
    const Case* const cases = reinterpret_cast<const Case*>(h + 1);
    if (!map(kBoard, kBoardBytes, false) || !map(kWindow, kWindowBytes, false) || !map(kCode, (h->code_bytes + 0x1FFFF) & ~0xFFFFu, true)) { print("oracle: the addresses are taken\n"); return 3; }
    uint8_t* const code = reinterpret_cast<uint8_t*>(kCode);
    memcpy(code, cases + h->cases, h->code_bytes);
    for (uint32_t n = 0; n < h->cases; ++n) {                            // jmp leave_case in place of nop, ret
        const uint32_t at = cases[n].exit;
        put(code + (at - kCode), 0xE9, 1);
        put(code + (at - kCode) + 1, reinterpret_cast<uint32_t>(&leave_case) - (at + 5), 4);
    }
    fill_window(pristine);
    catch_faults();
    if (!create(answers)) { print("oracle: cannot write\n"); return 2; }
    const Answers head = {kAnswersMagic, kVersion, h->cases, 0, hash(file, bytes)};
    output.good = write(&head, sizeof(head));
    for (uint32_t n = 0; n < h->cases; ++n) for (uint32_t k = 0; k < cases[n].runs; ++k) answer(cases[n], k);
    output.flush();
    return output.good ? 0 : 2;
}

}  // namespace oracle
