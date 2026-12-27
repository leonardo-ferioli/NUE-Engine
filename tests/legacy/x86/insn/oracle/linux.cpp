// i386 Linux by its system calls. A 64-bit kernel runs such a program when it was built with the 32-bit entry, as those of the distributions are.
#include "oracle.hpp"

namespace oracle {
const bool kHasFs = true, kKeepsStack = true;                            // signals have a stack of their own
namespace {

struct Arguments { uint32_t b, c, d, si, di, bp; };
[[gnu::naked, gnu::noinline]] int system_call(int, const Arguments*) {  // cdecl: number, arguments
    __asm__("pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
            "movl 20(%esp), %eax\n movl 24(%esp), %edi\n"
            "movl (%edi), %ebx\n movl 4(%edi), %ecx\n movl 8(%edi), %edx\n movl 12(%edi), %esi\n movl 20(%edi), %ebp\n movl 16(%edi), %edi\n"
            "int $0x80\n"
            "popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n");
}
int call(int number, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0, uint32_t si = 0, uint32_t di = 0, uint32_t bp = 0) {
    const Arguments a = {b, c, d, si, di, bp};
    return system_call(number, &a);
}
template <class T> uint32_t address(T* p) { return reinterpret_cast<uint32_t>(p); }
enum : int { kExit = 1, kRead = 3, kWrite = 4, kOpen = 5, kSigaction = 174, kSigaltstack = 186, kMmap = 192, kLseek = 19, kSetThreadArea = 243 };

int output = -1;
alignas(16) uint8_t signal_stack[0x10000];
struct Action { void (*handler)(int, void*, void*); uint32_t flags; void (*restorer)(); uint32_t mask[2]; };
struct Stack { void* base; uint32_t flags, bytes; };

[[gnu::naked]] void restore() { __asm__("movl $173, %eax\n int $0x80\n"); }

// ucontext: 20 bytes, then the registers as struct sigcontext has them: gs fs es ds edi esi ebp esp ebx edx ecx eax trapno err eip
void on_signal(int, void*, void* context) {
    uint32_t* const registers = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(context) + 20);
    const uint32_t eip = registers[14];
    if (eip - kCode > 0x01000000) lost(eip);
    board().state.vector = registers[12];
    registers[14] = address(&leave_case);
}

}  // namespace

bool map(uint32_t at, uint32_t bytes, bool execute) { return uint32_t(call(kMmap, at, bytes, execute ? 7 : 3, 0x100032, uint32_t(-1), 0)) == at; }     // private, anonymous, there or not at all
uint8_t* load(const char* path, uint32_t& bytes) {
    const int file = call(kOpen, address(path));
    if (file < 0) return nullptr;
    const int size = call(kLseek, uint32_t(file), 0, 2);
    call(kLseek, uint32_t(file), 0, 0);
    const uint32_t memory = uint32_t(call(kMmap, 0, uint32_t(size) + 1, 3, 0x22, uint32_t(-1), 0));
    for (uint32_t done = 0; done < uint32_t(size);) {
        const int n = call(kRead, uint32_t(file), memory + done, uint32_t(size) - done);
        if (n <= 0) return nullptr;
        done += uint32_t(n);
    }
    bytes = uint32_t(size);
    return reinterpret_cast<uint8_t*>(memory);
}
bool create(const char* path) { return (output = call(kOpen, address(path), 01 | 0100 | 01000, 0644)) >= 0; }
bool write(const void* data, uint32_t bytes) {
    for (uint32_t done = 0; done < bytes;) {
        const int n = call(kWrite, uint32_t(output), address(data) + done, bytes - done);
        if (n <= 0) return false;
        done += uint32_t(n);
    }
    return true;
}
void print(const char* text) {
    uint32_t n = 0;
    while (text[n]) ++n;
    call(kWrite, 1, address(text), n);
}
void stop(int code) { for (;;) call(kExit, uint32_t(code)); }

void catch_faults() {
    const Stack stack = {signal_stack, 0, sizeof(signal_stack)};
    call(kSigaltstack, address(&stack));
    const Action action = {on_signal, 0x04 | 0x04000000 | 0x08000000 | 0x40000000, restore, {0, 0}};     // SA_SIGINFO, RESTORER, ONSTACK, NODEFER
    static constexpr int kSignals[] = {4, 5, 7, 8, 11};                  // ILL TRAP BUS FPE SEGV
    for (const int& s : kSignals) call(kSigaction, uint32_t(s), address(&action), 0, 8);
    // fs: a segment of 4 GiB that begins at kFs, writable data of 32 bits
    uint32_t descriptor[4] = {0xFFFFFFFF, kFs, 0xFFFFF, 0x51};
    call(kSetThreadArea, address(descriptor));
    const uint16_t selector = uint16_t(descriptor[0] * 8 + 3);
    __asm__ __volatile__("movw %0, %%fs" : : "r"(selector));
}

extern "C" [[gnu::used]] void begin(uint32_t* stack) {                  // argc, argv...
    if (stack[0] != 3) { print("oracle <vectors> <answers>\n"); stop(2); }
    stop(run(reinterpret_cast<const char*>(stack[2]), reinterpret_cast<const char*>(stack[3])));
}

}  // namespace oracle

extern "C" [[gnu::naked, gnu::used]] void _start() { __asm__("movl %esp, %eax\n andl $-16, %esp\n subl $12, %esp\n pushl %eax\n call begin\n"); }
