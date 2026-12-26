// helper.dll: an entry point that hears of processes and threads, exports by name, by ordinal and forwarded, thread-local storage of its own.
#include "imports.h"
int _fltused = 1;
#define EXPORT __declspec(dllexport)
static volatile long attached, detached, process;
long _InterlockedIncrement(volatile long*);
#pragma intrinsic(_InterlockedIncrement)

s32 helper_entry(void* module, u32 reason, void* reserved) {
    (void)module; (void)reserved;
    if (reason == 1) process = 1;
    if (reason == 2) _InterlockedIncrement(&attached);
    if (reason == 3) _InterlockedIncrement(&detached);
    return 1;
}
EXPORT u32 helper_threads(u32 which) { return which == 0 ? (u32)process : which == 1 ? (u32)attached : (u32)detached; }
EXPORT double helper_mix(int a, double b, float c, u8 d, s64 e, float f) { return a + b * 2 + c * 4 + d * 8 + (double)e * 16 + f * 32; }
EXPORT int helper_apply(int (*callback)(int, void*), void* user, int n) { int sum = 0; for (int i = 0; i < n; ++i) sum += callback(i, user); return sum; }
static const char* const names[] = {"zero", "one", "two", "three"};         // pointers in the image: relocations
EXPORT const char* helper_name(u32 i) { return i < 4 ? names[i] : 0; }
EXPORT int helper_ordinal(int x) { return x * 3 + 1; }
EXPORT u32 helper_data[4] = {11, 22, 33, 44};
