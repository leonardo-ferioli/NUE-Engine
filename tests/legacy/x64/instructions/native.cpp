// The stub around the instruction, byte by byte: save the host's registers, load the guest's (the x87 unit's too), the instruction, store, restore. Everything it touches is at a fixed
// place in the same page, reached relative to rip, so it needs no register of its own.
#include "native.hpp"

#include "nue/vm.h"

#include <initializer_list>
#if defined(__x86_64__)
#include <cpuid.h>
#endif

namespace nue::x64test {
namespace {
constexpr size_t kPages = 0x4000, kCode = 0x1000;
// what is at the start of the page
constexpr uint32_t kRegisters = 0x000, kVectors = 0x080, kFlags = 0x280, kMxcsr = 0x288, kHostStack = 0x290, kHostMxcsr = 0x298, kHostVectors = 0x300;
constexpr uint32_t kX87 = 0x500, kHostX87 = 0x700;     // images of fxsave64: 512 bytes, aligned to 16. Only their x87 half matters

struct Writer {
    uint8_t* page;
    size_t at = kCode;
    void raw(std::initializer_list<uint8_t> bytes) { for (const uint8_t b : bytes) page[at++] = b; }
    void place(uint8_t extension, uint32_t target) {   // modrm for [rip + target], then the displacement
        page[at++] = uint8_t((extension & 7) << 3 | 5);
        const int32_t d = int32_t(target) - int32_t(at + 4);
        std::memcpy(page + at, &d, 4);
        at += 4;
    }
    void load64(unsigned r, uint32_t from) { raw({uint8_t(0x48 | (r >> 3) << 2), 0x8B}); place(uint8_t(r), from); }
    void store64(unsigned r, uint32_t to) { raw({uint8_t(0x48 | (r >> 3) << 2), 0x89}); place(uint8_t(r), to); }
    void load256(unsigned v, uint32_t from) { raw({0xC5, uint8_t(v < 8 ? 0xFC : 0x7C), 0x10}); place(uint8_t(v), from); }          // vmovups ymm, m256
    void store256(unsigned v, uint32_t to) { raw({0xC5, uint8_t(v < 8 ? 0xFC : 0x7C), 0x11}); place(uint8_t(v), to); }
    void mxcsr(bool load, uint32_t where) { raw({0x0F, 0xAE}); place(load ? 2 : 3, where); }
    void fxsave(uint32_t where) { raw({0x48, 0x0F, 0xAE}); place(0, where); }
    void fxrstor(uint32_t where) { raw({0x48, 0x0F, 0xAE}); place(1, where); }          // also writes xmm0..15 and MXCSR: those are loaded after it
};

// The x87 unit of a context (x64_x87.h) as fxsave64 writes it, and back. The image has the registers in the order of the stack, the context by their physical number.
void put_x87(const X64Context& c, uint8_t* image) {
    std::memset(image, 0, 512);
    const uint16_t status = uint16_t((c.fsw & 0x477F) | (c.ftop & 7) << 11 | (c.fsw & ~c.fcw & 0x3F ? 0x8080 : 0));
    std::memcpy(image, &c.fcw, 2);
    std::memcpy(image + 2, &status, 2);
    image[4] = c.ftag;
    std::memcpy(image + 24, &c.mxcsr, 4);
    for (unsigned i = 0; i < 8; ++i) std::memcpy(image + 32 + 16 * i, c.st[(c.ftop + i) & 7].b, 10);
}
void take_x87(X64Context& c, const uint8_t* image) {
    uint16_t status;
    std::memcpy(&c.fcw, image, 2);
    std::memcpy(&status, image + 2, 2);
    c.fsw = status & 0x477F;
    c.ftop = status >> 11 & 7;
    c.ftag = image[4];
    for (unsigned i = 0; i < 8; ++i) { uint8_t* const r = c.st[(c.ftop + i) & 7].b; std::memset(r, 0, 16); std::memcpy(r, image + 32 + 16 * i, 10); }
}

bool processor_has_avx() {
#if defined(__x86_64__)
    unsigned a, b, c, d;
    return __get_cpuid(1, &a, &b, &c, &d) && (c >> 27 & 1) && (c >> 28 & 1);
#else
    return false;
#endif
}
}  // namespace

Native::Native() {
    if (!processor_has_avx()) return;
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = kPages;
    void* base = nullptr;
    if (nue_vm_reserve(&desc, &region_, &base) != NUE_OK) return;
    if (nue_vm_commit(region_, 0, kPages, NUE_VM_READ | NUE_VM_WRITE | NUE_VM_EXEC) != NUE_OK) { nue_vm_release(region_); region_ = 0; return; }
    page_ = static_cast<uint8_t*>(base);
}
Native::~Native() { if (region_) nue_vm_release(region_); }

std::string Native::name() {
#if defined(__x86_64__)
    unsigned words[13] = {};                           // 48 characters, and a 0 after them
    for (unsigned i = 0; i < 3; ++i) if (!__get_cpuid(0x80000002u + i, &words[4 * i], &words[4 * i + 1], &words[4 * i + 2], &words[4 * i + 3])) return "a processor without a name";
    return reinterpret_cast<const char*>(words);
#else
    return "not an x86-64 processor";
#endif
}

void Native::load(const uint8_t* code, size_t bytes) {
    Writer w{page_};
    w.raw({0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x9C});             // push rbx rbp rsi rdi r12 r13 r14 r15; pushfq
    w.store64(4, kHostStack);
    w.mxcsr(false, kHostMxcsr);
    for (unsigned v = 0; v < 16; ++v) w.store256(v, kHostVectors + 32 * v);
    w.fxsave(kHostX87);
    w.fxrstor(kX87);
    w.mxcsr(true, kMxcsr);
    for (unsigned v = 0; v < 16; ++v) w.load256(v, kVectors + 32 * v);
    w.raw({0xFF}); w.place(6, kFlags); w.raw({0x9D});                                                  // push flags; popfq. Nothing after this changes them
    for (unsigned r = 0; r < 16; ++r) if (r != 4) w.load64(r, kRegisters + 8 * r);
    w.load64(4, kRegisters + 8 * 4);
    std::memcpy(page_ + w.at, code, bytes);
    w.at += bytes;
    for (unsigned r = 0; r < 16; ++r) w.store64(r, kRegisters + 8 * r);
    w.load64(4, kHostStack);
    w.raw({0x9C, 0x8F}); w.place(0, kFlags);                                                           // pushfq; pop flags
    for (unsigned v = 0; v < 16; ++v) w.store256(v, kVectors + 32 * v);
    w.mxcsr(false, kMxcsr);
    w.fxsave(kX87);
    w.fxrstor(kHostX87);
    for (unsigned v = 0; v < 16; ++v) w.load256(v, kHostVectors + 32 * v);
    w.mxcsr(true, kHostMxcsr);
    w.raw({0x9D, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3});       // popfq; pop r15 r14 r13 r12 rdi rsi rbp rbx; ret
}

void Native::run(X64Context& c) {
    std::memcpy(page_ + kRegisters, c.r, sizeof c.r);
    std::memcpy(page_ + kVectors, c.v, sizeof c.v);
    uint64_t flags = x64_flags_word(c);
    std::memcpy(page_ + kFlags, &flags, 8);
    std::memcpy(page_ + kMxcsr, &c.mxcsr, 4);
    put_x87(c, page_ + kX87);
    reinterpret_cast<void (*)()>(reinterpret_cast<uintptr_t>(page_ + kCode))();
    std::memcpy(c.r, page_ + kRegisters, sizeof c.r);
    std::memcpy(c.v, page_ + kVectors, sizeof c.v);
    std::memcpy(&flags, page_ + kFlags, 8);
    std::memcpy(&c.mxcsr, page_ + kMxcsr, 4);
    take_x87(c, page_ + kX87);
    x64_set_flags_word(c, flags);
}

}  // namespace nue::x64test
