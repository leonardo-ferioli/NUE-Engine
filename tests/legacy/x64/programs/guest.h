// What the programs of this folder share. One source is compiled three times: for this machine, whose answers are the expected ones, and with GUEST for Windows
// on x86-64 (Xbox One's dialect) and for PlayStation 4. No header of an SDK or of a C library: neither console's is here.
//
// A program reports numbers through `put`, the one function it imports. What the language leaves to the machine is not reported: the size of `long`, whether
// `char` has a sign, padding, the sign of a NaN, a result that has no exact rounding.
#pragma once
typedef __UINT8_TYPE__ u8;
typedef __INT8_TYPE__ s8;
typedef __UINT16_TYPE__ u16;
typedef __INT16_TYPE__ s16;
typedef __UINT32_TYPE__ u32;
typedef __INT32_TYPE__ s32;
typedef __UINT64_TYPE__ u64;
typedef __INT64_TYPE__ s64;
typedef __SIZE_TYPE__ usize;

// The console's compiler has __declspec as well, and goes by it alone: what it does not name stays inside the module.
#if defined(GUEST) && (defined(_WIN32) || defined(__SCE__) || defined(__ORBIS__))
#define IMPORT extern __declspec(dllimport)
#define EXPORT __declspec(dllexport)
#elif defined(GUEST)
#define IMPORT extern __attribute__((visibility("default")))
#define EXPORT __attribute__((visibility("default")))
#else
#define IMPORT extern
#define EXPORT
#endif
#define NOINLINE __attribute__((noinline))

#if defined(__cplusplus)
extern "C" {
#endif
IMPORT void put(const char* name, u64 value);

// Of the C library: a guest has its own (support.c), as a title has one linked in or in a module.
void* memcpy(void* to, const void* from, usize bytes);
void* memmove(void* to, const void* from, usize bytes);
void* memset(void* to, int value, usize bytes);
int memcmp(const void* a, const void* b, usize bytes);
usize strlen(const char* text);
#if defined(__cplusplus)
}
#endif
