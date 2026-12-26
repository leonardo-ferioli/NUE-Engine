// title.exe: runs from its entry point, uses the system and helper.dll, and writes report.txt in the current folder.
#include "imports.h"
IMPORT u32 helper_threads(u32);
IMPORT double helper_mix(int, double, float, u8, s64, float);
IMPORT int helper_apply(int (*)(int, void*), void*, int);
IMPORT const char* helper_name(u32);
IMPORT const char* helper_forwarded(u32);
IMPORT int helper_ordinal(int);
extern IMPORT u32 helper_data[4];
#if TITLE_MISSING
IMPORT int not_there(int);
#endif
int _fltused = 1;
void* memset(void* d, int v, u64 n) { u8* p = d; while (n--) *p++ = (u8)v; return d; }
void* memcpy(void* d, const void* s, u64 n) { u8* p = d; const u8* q = s; while (n--) *p++ = *q++; return d; }

// Thread-local storage as the compiler's runtime declares it.
unsigned long _tls_index;
#pragma section(".tls")
#pragma section(".tls$ZZZ")
#pragma section(".CRT$XLB", read)
#pragma section(".CRT$XLZ", read)
__declspec(allocate(".tls")) char _tls_start = 0;
__declspec(allocate(".tls$ZZZ")) char _tls_end = 0;
static volatile long tls_calls[4];
long _InterlockedIncrement(volatile long*);
long _InterlockedExchangeAdd(volatile long*, long);
#pragma intrinsic(_InterlockedIncrement, _InterlockedExchangeAdd)
static void tls_callback(void* module, unsigned long reason, void* reserved) { (void)module; (void)reserved; if (reason < 4) _InterlockedIncrement(&tls_calls[reason]); }
__declspec(allocate(".CRT$XLB")) void (*const tls_callbacks[])(void*, unsigned long, void*) = {tls_callback};
__declspec(allocate(".CRT$XLZ")) void (*const tls_callbacks_end)(void*, unsigned long, void*) = 0;
#pragma const_seg(".rdata$T")
const struct { const void *start, *end; void *index; const void* callbacks; u32 zeros, characteristics; } _tls_used = {&_tls_start, &_tls_end, &_tls_index, tls_callbacks, 0, 0};
#pragma const_seg()
#pragma comment(linker, "/INCLUDE:_tls_used")
static __declspec(thread) int local = 1000;
static __declspec(thread) int local_zero;

static HANDLE report;
static void text(const char* s) { u32 n = 0, w; while (s[n]) ++n; WriteFile(report, s, n, &w, 0); }
static void number(const char* name, s64 v) {
    char t[24]; int i = 23; u64 u = v < 0 ? 0 - (u64)v : (u64)v;
    t[i] = 0; do { t[--i] = (char)('0' + u % 10); u /= 10; } while (u); if (v < 0) t[--i] = '-';
    text(name); text(" "); text(t + i); text("\r\n");
}

static struct { _Alignas(8) u8 bytes[40]; } section;
static HANDLE go;
static volatile int shared;
static int thread_body(void* p) {
    local += (int)(u64)p; local_zero = 5;
    WaitForSingleObject(go, 0xFFFFFFFF);
    for (int i = 0; i < 1000; ++i) { EnterCriticalSection(&section); shared = shared + 1; LeaveCriticalSection(&section); }
    if ((u64)p == 3) ExitThread(4000);
    return local + local_zero;
}
static int square(int i, void* user) { *(int*)user += 1; return i * i; }

static void *main_fiber, *other_fiber;
static int fiber_steps;
static void fiber_body(void* p) { for (;;) { fiber_steps += (int)(u64)p; SwitchToFiber(main_fiber); } }

static u32 hash(const u8* p, u64 n) { u32 h = 2166136261u; while (n--) h = (h ^ *p++) * 16777619u; return h; }
static __declspec(noinline) double series(int n) { double s = 0; for (int i = 1; i <= n; ++i) s += (i & 1 ? 1.0 : -1.0) / (2 * i - 1); return s * 4; }
static __declspec(noinline) int choose(int x) { switch (x) { case 0: return 7; case 1: return 11; case 2: return 13; case 3: return 17; case 4: return 19; case 5: return 23; case 6: return 29; case 9: return -1; default: return 0; } }

u32 title_entry(void) {
    report = CreateFileA("report.txt", 0x40000000, 0, 0, 2, 0x80, 0);
    if (report == (HANDLE)-1) return 1;
    text("title\r\n");
    number("tls callbacks at start", tls_calls[1]);
    number("helper attached", helper_threads(0));
    number("local", local + local_zero);
    InitializeCriticalSectionEx(&section, 0, 0);
    go = CreateEventW(0, 1, 0, 0);
    HANDLE threads[4];
    for (u64 i = 0; i < 4; ++i) threads[i] = CreateThread(0, 0, (u32 (*)(void*))thread_body, (void*)i, 0, 0);
    SetEvent(go);
    number("wait", WaitForMultipleObjects(4, threads, 1, 20000));
    for (int i = 0; i < 4; ++i) { u32 code; GetExitCodeThread(threads[i], &code); number("thread", code); CloseHandle(threads[i]); }
    number("shared", shared);
    number("local of the first thread", local + local_zero);
    number("tls callbacks of threads", tls_calls[2] + tls_calls[3] * 100);
    number("helper heard", helper_threads(1) + helper_threads(2) * 100);

    number("mix", (s64)(helper_mix(1, 0.5, 2.25f, 3, -4, 5.5f) * 1000));
    int calls = 0;
    number("apply", helper_apply(square, &calls, 10)); number("callbacks", calls);
    text(helper_name(2)); text(" "); text(helper_forwarded(3)); text("\r\n");
    number("ordinal", helper_ordinal(5)); number("data", helper_data[0] + helper_data[3]);
    static const u16 helper[] = {'h', 'e', 'l', 'p', 'e', 'r', 0};
    void* module = GetModuleHandleW(helper);
    int (*by_ordinal)(int) = (int (*)(int))GetProcAddress(module, (const char*)77);
    number("looked up", by_ordinal ? by_ordinal(10) : -1);
    const char* (*by_name)(u32) = (const char* (*)(u32))GetProcAddress(module, "helper_name");
    text(by_name ? by_name(1) : "?"); text("\r\n");
    number("not exported", GetProcAddress(module, "nothing") != 0); number("error", GetLastError());

    main_fiber = ConvertThreadToFiber(0);
    other_fiber = CreateFiber(0, fiber_body, (void*)3);
    for (int i = 0; i < 5; ++i) SwitchToFiber(other_fiber);
    DeleteFiber(other_fiber);
    number("fiber", fiber_steps);

    u8* memory = VirtualAlloc(0, 1 << 20, 0x3000, 4);
    for (u32 i = 0; i < 1 << 20; ++i) memory[i] = (u8)(i * i >> 3);
    number("hash", hash(memory, 1 << 20));
    number("free", VirtualFree(memory, 0, 0x8000));
    number("pi", (s64)(series(100000) * 1e12));
    int sum = 0; for (int i = -2; i < 12; ++i) sum = sum * 3 + choose(i); number("switch", sum);
    u16 wide[16]; number("wide", MultiByteToWideChar(65001, 0, "a\xC3\xB1o", -1, wide, 16)); number("letter", wide[1]);
    text("end\r\n");
    CloseHandle(report);
#if TITLE_MISSING
    return (u32)not_there(5);
#else
    return 123;
#endif
}
