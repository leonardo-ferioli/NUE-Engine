// What unwinder.cpp gives to cxx_runtime.cpp: the first level of the Itanium C++ ABI's exceptions, in the names and numbers of its text. Guest code of the
// PlayStation 4 programs only.
#pragma once
#include "guest.h"

// The registers by DWARF's numbers: rax rdx rcx rbx rsi rdi rbp rsp r8 to r15, and the address where the code goes on.
enum : unsigned { kRax = 0, kRdx = 1, kRsp = 7, kReturn = 16, kRegisters = 17 };
struct Registers { u64 r[kRegisters]; };

// Little-endian numbers one after the other, and the forms of addresses in the tables of exceptions.
class Tables {
public:
    explicit Tables(const u8* at) : at(at) {}
    template <class T> T number() { T v; memcpy(&v, at, sizeof v); at += sizeof v; return v; }
    u64 uleb() { u64 v = 0; for (unsigned shift = 0;; shift += 7) { const u8 b = *at++; v |= static_cast<u64>(b & 0x7F) << shift; if (!(b & 0x80)) return v; } }
    s64 sleb() {
        u64 v = 0;
        unsigned shift = 0;
        u8 b;
        do { b = *at++; v |= static_cast<u64>(b & 0x7F) << shift; shift += 7; } while (b & 0x80);
        if (shift < 64 && (b & 0x40)) v |= ~static_cast<u64>(0) << shift;
        return static_cast<s64>(v);
    }
    u64 address(u8 form) {                               // 0 stays 0 whatever it is relative to
        const u64 here = reinterpret_cast<u64>(at);
        u64 v = 0;
        switch (form & 0x0F) {
        case 0x00: case 0x04: case 0x0C: v = number<u64>(); break;
        case 0x01: v = uleb(); break;
        case 0x02: v = number<u16>(); break;
        case 0x03: v = number<u32>(); break;
        case 0x09: v = static_cast<u64>(sleb()); break;
        case 0x0A: v = static_cast<u64>(static_cast<s64>(number<s16>())); break;
        case 0x0B: v = static_cast<u64>(static_cast<s64>(number<s32>())); break;
        default: __builtin_trap();
        }
        if (v == 0) return 0;
        if ((form & 0x70) == 0x10) v += here;
        else if (form & 0x70) __builtin_trap();
        if (form & 0x80) memcpy(&v, reinterpret_cast<const void*>(v), 8);
        return v;
    }
    const u8* at;
};

enum _Unwind_Reason_Code : int { _URC_NO_REASON = 0, _URC_FATAL_PHASE2_ERROR = 2, _URC_FATAL_PHASE1_ERROR = 3, _URC_END_OF_STACK = 5, _URC_HANDLER_FOUND = 6,
                                 _URC_INSTALL_CONTEXT = 7, _URC_CONTINUE_UNWIND = 8 };
enum : int { _UA_SEARCH_PHASE = 1, _UA_CLEANUP_PHASE = 2, _UA_HANDLER_FRAME = 4 };
struct alignas(16) _Unwind_Exception { u64 exception_class; void (*exception_cleanup)(int, _Unwind_Exception*); u64 private_1, private_2; };
struct _Unwind_Context;                                  // a function on its way out, for its personality routine

extern "C" {
_Unwind_Reason_Code _Unwind_RaiseException(_Unwind_Exception* exception);                                 // returns only when nobody takes it
void _Unwind_Resume(_Unwind_Exception* exception);                                                        // a landing pad has cleaned up: go on
u64 _Unwind_GetIPInfo(_Unwind_Context* context, int* before_instruction);
u64 _Unwind_GetLanguageSpecificData(_Unwind_Context* context);
u64 _Unwind_GetRegionStart(_Unwind_Context* context);
void _Unwind_SetGR(_Unwind_Context* context, int index, u64 value);
void _Unwind_SetIP(_Unwind_Context* context, u64 value);
}
