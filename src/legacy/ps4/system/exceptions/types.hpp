// Signals as the title's memory has them: FreeBSD's structures (sys/signal.h, and ucontext.h of amd64), with the console's room for the vector registers.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::ps4::system::exceptions {

inline constexpr int32_t kSignals = 128;
enum Signal : int32_t {
    kSigHup = 1, kSigIll = 4, kSigAbort = 6, kSigFpe = 8, kSigKill = 9, kSigBus = 10, kSigSegv = 11, kSigUrgent = 16, kSigStop = 17, kSigContinue = 19, kSigChild = 20, kSigIo = 23,
    kSigWindow = 28, kSigInfo = 29, kSigUser1 = 30, kSigThread = 32,
};

struct SignalSet {
    uint32_t bits[4] = {};
    static bool possible(int32_t s) { return s >= 1 && s <= kSignals; }
    bool has(int32_t s) const { return bits[(s - 1) >> 5] >> ((s - 1) & 31) & 1; }
    void add(int32_t s) { bits[(s - 1) >> 5] |= 1u << ((s - 1) & 31); }
    void remove(int32_t s) { bits[(s - 1) >> 5] &= ~(1u << ((s - 1) & 31)); }
    void add(const SignalSet& o) { for (int i = 0; i < 4; ++i) bits[i] |= o.bits[i]; }
    void remove(const SignalSet& o) { for (int i = 0; i < 4; ++i) bits[i] &= ~o.bits[i]; }
    int32_t first() const { for (int32_t s = 1; s <= kSignals; ++s) if (has(s)) return s; return 0; }
    bool empty() const { return !(bits[0] | bits[1] | bits[2] | bits[3]); }
};
static_assert(sizeof(SignalSet) == 16);

enum ActionFlag : int32_t { kOnStack = 1, kRestart = 2, kOnce = 4, kNotBlocked = 0x10, kWithInfo = 0x40 };
inline constexpr uint64_t kDefault = 0, kIgnore = 1, kFailed = ~uint64_t(0);         // instead of the address of a handler
struct Action { uint64_t handler = kDefault; int32_t flags = 0; SignalSet mask; };
static_assert(sizeof(Action) == 0x20);

enum StackFlag : int32_t { kStackInUse = 1, kNoStack = 4 };
struct SignalStack { uint64_t address = 0, bytes = 0; int32_t flags = kNoStack, unused = 0; };
static_assert(sizeof(SignalStack) == 24);

enum SignalCode : int32_t { kByUser = 0x10001, kByQueue = 0x10002, kByThread = 0x10007 };
struct SignalInfo {
    int32_t signal, error, code, process;
    uint32_t user;
    int32_t status;
    uint64_t address, value;
    uint64_t reason[5];
};
static_assert(sizeof(SignalInfo) == 0x50);

struct MachineContext {
    uint64_t on_stack;
    uint64_t rdi, rsi, rdx, rcx, r8, r9, rax, rbx, rbp, r10, r11, r12, r13, r14, r15;
    uint32_t trap;
    uint16_t fs, gs;
    uint64_t address;
    uint32_t flags;
    uint16_t es, ds;
    uint64_t error, rip, cs, rflags, rsp, ss;
    uint64_t bytes, float_format, float_owner;
    uint64_t last_branch_from, last_branch_to, spare[2];
    uint64_t float_state[104];                                              // what xsave leaves: 512 bytes of fxsave, a header, the upper halves of ymm0 to ymm15
    uint64_t fs_base, gs_base;
    uint64_t more[6];
};
static_assert(sizeof(MachineContext) == 0x480 && offsetof(MachineContext, trap) == 0x80 && offsetof(MachineContext, rip) == 0xA0 && offsetof(MachineContext, float_state) == 0x100);

struct UserContext {
    SignalSet blocked;                                                      // which signals the thread had blocked, and has again when the handler returns
    int32_t console[12];
    MachineContext machine;
    uint64_t link;
    SignalStack stack;
    int32_t flags, unused[4];
    uint32_t to_the_end[3];
};
static_assert(sizeof(UserContext) == 0x500 && offsetof(UserContext, machine) == 0x40 && offsetof(UserContext, link) == 0x4C0);

}  // namespace nue::legacy::ps4::system::exceptions
