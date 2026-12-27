// What a title sees of an exception in its memory. Layouts and flags from nxdk's lib/xboxkrnl/xboxdef.h (CC0-1.0). The context record is this console's own: its
// floating-point area is an fxsave image, so the registers lie elsewhere than in a Windows program.
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

namespace nue::legacy::xbox::system::seh {

struct ExceptionRecord { uint32_t Code, Flags, Record, Address, Parameters, Information[15]; };     // Record: the exception that led to this one
struct FloatSaveArea {                                                          // 512 bytes of fxsave, and a word of the kernel's
    uint16_t ControlWord, StatusWord, TagWord, ErrorOpcode;
    uint32_t ErrorOffset, ErrorSelector, DataOffset, DataSelector, MxCsr, MxCsrMask;
    uint8_t Registers[128], Xmm[128], Reserved[224];
    uint32_t Cr0NpxState;
};
struct Context {
    uint32_t ContextFlags;
    FloatSaveArea FloatSave;
    uint32_t Edi, Esi, Ebx, Edx, Ecx, Eax, Ebp, Eip, SegCs, EFlags, Esp, SegSs;
};
struct Frame { uint32_t Next, Handler; };                                       // the chain at fs:[0]; what follows is the compiler's

inline constexpr uint32_t kNoFrame = 0xFFFFFFFF;                                // the end of the chain

enum : uint32_t { kNoncontinuable = 1, kUnwinding = 2, kExitUnwind = 4, kStackInvalid = 8, kNestedCall = 0x10 };                      // ExceptionRecord::Flags
enum : uint32_t { kContinueExecution = 0, kContinueSearch = 1, kNestedException = 2, kCollidedUnwind = 3 };                          // what a handler answers
enum : uint32_t {                                                               // Context::ContextFlags
    kContextControl = 1, kContextInteger = 2, kContextSegments = 4, kContextFloat = 8, kContextExtended = 0x20,
    kContextFull = 0x10007,                                                     // what ExRaiseException and RtlUnwind fill
    kContextAll = 0x1002B,                                                      // everything else: with the floating-point unit
};
enum : uint32_t {
    kAccessViolation = 0xC0000005, kIllegalInstruction = 0xC000001D, kNoncontinuableException = 0xC0000025, kInvalidDisposition = 0xC0000026, kUnwind = 0xC0000027,
    kBadStack = 0xC0000028, kInvalidUnwindTarget = 0xC0000029, kArrayBounds = 0xC000008C, kFloatDenormal = 0xC000008D, kFloatUnderflow = 0xC0000093,
    kDivideByZero = 0xC0000094, kIntegerOverflow = 0xC0000095, kPrivilegedInstruction = 0xC0000096, kBreakpoint = 0x80000003, kSingleStep = 0x80000004,
    kCxxThrow = 0xE06D7363,                                                     // three parameters: a number, the object, what is known of its type
};

static_assert(sizeof(ExceptionRecord) == 0x50 && offsetof(ExceptionRecord, Information) == 0x14);
static_assert(sizeof(FloatSaveArea) == 516 && offsetof(FloatSaveArea, Registers) == 0x20 && offsetof(FloatSaveArea, Xmm) == 0xA0);
static_assert(sizeof(Context) == 0x238 && offsetof(Context, Edi) == 0x208 && offsetof(Context, Ecx) == 0x218 && offsetof(Context, Eip) == 0x224 && offsetof(Context, Esp) == 0x230);

}  // namespace nue::legacy::xbox::system::seh
