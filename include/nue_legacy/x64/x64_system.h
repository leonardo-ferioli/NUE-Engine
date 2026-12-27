// What belongs to no other family: xgetbv, rdtsc, fences; MXCSR and the instructions that save and load the whole state of the processor; and the ones too large to inline or
// too odd to share: AES, carry-less multiplication, the string compares of SSE4.2, SSE4A. Written with src/legacy/x64/recomp/emit_system.cpp; what is covered and where it
// differs from the processor: src/legacy/x64/recomp/notes/system.md. Included by x64_context.h after the headers of all other families.
#ifndef NUE_LEGACY_X64_SYSTEM_H
#define NUE_LEGACY_X64_SYSTEM_H

#include "x64_avx.h"

#include <bit>
#if defined(__SSE4_2__) && !defined(X64_PORTABLE_STRINGS)
#include <nmmintrin.h>
#define X64_HOST_STRINGS 1            // the compiler may use the processor's own string compares
#endif

X64_INLINE void x64_xgetbv(X64Context& c) { c.r[X64_RAX] = 7; c.r[X64_RDX] = 0; }     // x87, SSE and AVX state enabled, as leaf 0xD of the two consoles' cpuid says
X64_INLINE void x64_read_tsc(X64Context& c) {
    const uint64_t t = x64_rdtsc();
    c.r[X64_RAX] = uint32_t(t);
    c.r[X64_RDX] = t >> 32;
}
X64_INLINE void x64_fence() {
#if defined(__GNUC__) || defined(__clang__)
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

// ---------------------------------------------------------------------------------------------------- MXCSR, and the state as a whole
// The compiler takes arithmetic for something that nothing around it can change, and may move a division across an instruction that changes how the processor rounds. The
// values of generated code live in the context, so it is enough that the compiler believes them read and written here: what was calculated before is stored before, what comes
// after starts from memory again. The context is an operand, because generated functions declare theirs `restrict`, and such memory is not covered by "memory" alone.
X64_INLINE void x64_mode_barrier(X64Context& c) {
#if defined(__GNUC__) || defined(__clang__)
    __asm__ volatile("" : : "r"(&c) : "memory");
#else
    (void)c;
#endif
}

// runtime/save_state.cpp. `instruction` is the address of the instruction, for the trap when the processor would refuse what is in memory (a general protection fault): bits of
// MXCSR that do not exist, a header that names parts the processor does not have. Those that load a mode stand between two x64_mode_barrier in the generated code.
inline constexpr uint32_t kX64MxcsrBits = 0x2FFFF;                               // the 16 of the manuals, and bit 17, which AMD's processors have (misaligned access)
void x64_ldmxcsr(X64Context& c, uint32_t value, uint64_t instruction);
void x64_fxsave(const X64Context& c, uint64_t address);                          // 512 bytes, of which the last 96 are left alone
void x64_fxrstor(X64Context& c, uint64_t address, uint64_t instruction);
void x64_xsave(const X64Context& c, uint64_t address);                           // 832 bytes; edx:eax says which parts
void x64_xsaveopt(const X64Context& c, uint64_t address);                        // the same without the x87 unit if it is as fninit and zeros leave it
void x64_xrstor(X64Context& c, uint64_t address, uint64_t instruction);

// ---------------------------------------------------------------------------------------------------- AES, carry-less multiplication
// They work on the low 128 bits and leave the upper half alone; the VEX forms are made of them by x64_vex128 (x64_avx.h).
// Whether the host's own instructions do the work: found out when the program starts. A test sets it to false to have the portable code.
extern bool x64_host_crypto;                                                     // runtime/aes.cpp

void x64_aesenc(V256& d, const V256& key);                                       // runtime/aes.cpp
void x64_aesenclast(V256& d, const V256& key);
void x64_aesdec(V256& d, const V256& key);
void x64_aesdeclast(V256& d, const V256& key);
void x64_aesimc(V256& d, const V256& s);
void x64_aeskeygen(V256& d, const V256& s, uint32_t round_constant);
template <uint8_t imm> X64_INLINE void x64_aeskeygenassist(V256& d, const V256& s) { x64_aeskeygen(d, s, imm); }

void x64_clmul(V256& d, uint64_t a, uint64_t b);                                 // runtime/clmul.cpp: 127 bits
template <uint8_t imm> X64_INLINE void x64_pclmulqdq(V256& d, const V256& s) { x64_clmul(d, d.q[imm & 1], s.q[imm >> 4 & 1]); }

// ---------------------------------------------------------------------------------------------------- SSE4A
// A field of the low 64 bits; six bits of `length` and `index` count, and a length of 0 stands for 64. AMD's manual leaves two things open, and they are here as its processors
// have them: a field that reaches past bit 63 is cut off there, and bits 64 to 127 of the result are 0.
X64_INLINE uint64_t x64_field(uint32_t length) { return ~uint64_t(0) >> ((64 - (length & 63)) & 63); }
X64_INLINE void x64_extrq(V256& d, uint32_t length, uint32_t index) { x64_set_qword(d, (x64_low_qword(d) >> (index & 63)) & x64_field(length)); }
X64_INLINE void x64_insertq(V256& d, uint64_t v, uint32_t length, uint32_t index) {
    const uint64_t field = x64_field(length) << (index & 63);
    x64_set_qword(d, (x64_low_qword(d) & ~field) | ((v << (index & 63)) & field));
}

// ---------------------------------------------------------------------------------------------------- the string compares of SSE4.2
// Operand 1, `a`, is what is looked for: a set of characters, pairs that are ranges, or a string. Operand 2, `b`, is where. The immediate: bits 0 and 1 the elements (bytes or
// words, with a sign or not), 2 and 3 the comparison (any of the set, in a range, equal at the same place, the string starts here), 4 and 5 what is negated, 6 which end the
// index counts from, or that the mask has whole elements. Bit 7 means nothing.
// One bit per element of b, after the negation: IntRes2 of the manuals. The lengths are at most the number of elements.                        runtime/compare_strings.cpp
uint32_t x64_compare_strings(const V256& a, const V256& b, uint32_t a_length, uint32_t b_length, uint32_t imm);
uint32_t x64_string_length(const V256& v, uint32_t imm);                         // elements before the first 0

template <uint8_t imm> inline constexpr uint32_t kX64StringElements = imm & 1 ? 8 : 16;
template <uint8_t imm, class T> X64_INLINE uint32_t x64_explicit_length(T n) {   // of eax and edx, or with REX.W of rax and rdx: without the sign, and no more than there are
    const T m = n >> (sizeof(T) * 8 - 1) ? T(0 - n) : n;
    return m < kX64StringElements<imm> ? uint32_t(m) : kX64StringElements<imm>;
}

// The answers of one comparison, by the lengths that the zeros in the strings give and by lengths in registers.
#if defined(X64_HOST_STRINGS)
template <uint8_t imm> struct X64ImplicitStrings {
    __m128i a, b;
    X64_INLINE X64ImplicitStrings(const V256& x, const V256& y) : a(x64_i(x)), b(x64_i(y)) {}
    X64_INLINE uint32_t index() const { return uint32_t(_mm_cmpistri(a, b, imm)); }
    X64_INLINE __m128i mask() const { return _mm_cmpistrm(a, b, imm); }
    X64_INLINE bool any() const { return _mm_cmpistrc(a, b, imm) != 0; }
    X64_INLINE bool first() const { return _mm_cmpistro(a, b, imm) != 0; }
    X64_INLINE bool a_ends() const { return _mm_cmpistrs(a, b, imm) != 0; }
    X64_INLINE bool b_ends() const { return _mm_cmpistrz(a, b, imm) != 0; }
};
template <uint8_t imm> struct X64ExplicitStrings {
    __m128i a, b;
    int m, n;
    X64_INLINE X64ExplicitStrings(const V256& x, const V256& y, uint32_t a_length, uint32_t b_length) : a(x64_i(x)), b(x64_i(y)), m(int(a_length)), n(int(b_length)) {}
    X64_INLINE uint32_t index() const { return uint32_t(_mm_cmpestri(a, m, b, n, imm)); }
    X64_INLINE __m128i mask() const { return _mm_cmpestrm(a, m, b, n, imm); }
    X64_INLINE bool any() const { return _mm_cmpestrc(a, m, b, n, imm) != 0; }
    X64_INLINE bool first() const { return _mm_cmpestro(a, m, b, n, imm) != 0; }
    X64_INLINE bool a_ends() const { return _mm_cmpestrs(a, m, b, n, imm) != 0; }
    X64_INLINE bool b_ends() const { return _mm_cmpestrz(a, m, b, n, imm) != 0; }
};
#else
template <uint8_t imm> struct X64ExplicitStrings {
    uint32_t bits;
    bool a_short, b_short;
    X64_INLINE X64ExplicitStrings(const V256& a, const V256& b, uint32_t a_length, uint32_t b_length)
        : bits(x64_compare_strings(a, b, a_length, b_length, imm)), a_short(a_length < kX64StringElements<imm>), b_short(b_length < kX64StringElements<imm>) {}
    X64_INLINE uint32_t index() const { return bits == 0 ? kX64StringElements<imm> : imm & 0x40 ? 31u - uint32_t(std::countl_zero(bits)) : uint32_t(std::countr_zero(bits)); }
    X64_INLINE simde__m128i mask() const {
        V256 r{};
        if constexpr ((imm & 0x40) == 0) r.q[0] = bits;
        else if constexpr ((imm & 1) != 0) { for (unsigned i = 0; i < 8; ++i) r.w[i] = uint16_t(0 - (bits >> i & 1)); }
        else { for (unsigned i = 0; i < 16; ++i) r.b[i] = uint8_t(0 - (bits >> i & 1)); }
        return x64_i(r);
    }
    X64_INLINE bool any() const { return bits != 0; }
    X64_INLINE bool first() const { return (bits & 1) != 0; }
    X64_INLINE bool a_ends() const { return a_short; }
    X64_INLINE bool b_ends() const { return b_short; }
};
template <uint8_t imm> struct X64ImplicitStrings : X64ExplicitStrings<imm> {
    X64_INLINE X64ImplicitStrings(const V256& a, const V256& b) : X64ExplicitStrings<imm>(a, b, x64_string_length(a, imm), x64_string_length(b, imm)) {}
};
#endif

template <class Strings> X64_INLINE void x64_string_flags(X64Context& c, const Strings& s, uint32_t live) {
    if (live & X64_F_CF) c.cf = s.any();
    if (live & X64_F_ZF) c.zf = s.b_ends();
    if (live & X64_F_SF) c.sf = s.a_ends();
    if (live & X64_F_OF) c.of = s.first();
    if (live & X64_F_AF) c.af = 0;
    if (live & X64_F_PF) c.pf = 0;
}
template <bool vex> X64_INLINE void x64_set_string_mask(X64Context& c, simde__m128i mask) {      // xmm0; the VEX form clears what is above
    if constexpr (vex) { V256 r{}; x64_set_i(r, mask); c.v[0] = r; }
    else x64_set_i(c.v[0], mask);
}

template <uint8_t imm> X64_INLINE void x64_pcmpistri(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    const X64ImplicitStrings<imm> s(a, b);
    x64_string_flags(c, s, live);
    c.r[X64_RCX] = s.index();
}
template <uint8_t imm, bool vex> X64_INLINE void x64_pcmpistrm(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    const X64ImplicitStrings<imm> s(a, b);
    x64_string_flags(c, s, live);
    x64_set_string_mask<vex>(c, s.mask());
}
template <uint8_t imm, class T> X64_INLINE void x64_pcmpestri(X64Context& c, const V256& a, const V256& b, uint32_t live) {       // T: how much of rax and rdx counts
    const X64ExplicitStrings<imm> s(a, b, x64_explicit_length<imm>(T(c.r[X64_RAX])), x64_explicit_length<imm>(T(c.r[X64_RDX])));
    x64_string_flags(c, s, live);
    c.r[X64_RCX] = s.index();
}
template <uint8_t imm, class T, bool vex> X64_INLINE void x64_pcmpestrm(X64Context& c, const V256& a, const V256& b, uint32_t live) {
    const X64ExplicitStrings<imm> s(a, b, x64_explicit_length<imm>(T(c.r[X64_RAX])), x64_explicit_length<imm>(T(c.r[X64_RDX])));
    x64_string_flags(c, s, live);
    x64_set_string_mask<vex>(c, s.mask());
}

#endif  // NUE_LEGACY_X64_SYSTEM_H
