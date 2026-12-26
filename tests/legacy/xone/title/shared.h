// What the programs written in C++ share: the runtime library as Visual C++ declares it, the report, and an object that counts itself.
#pragma once
extern "C" {
#include "imports.h"
}
typedef unsigned long long size_t_;
extern "C" {
IMPORT void qsort(void*, u64, u64, int (*)(const void*, const void*));
IMPORT void* malloc(u64);
IMPORT void free(void*);
IMPORT int sprintf_s(char*, u64, const char*, ...);
IMPORT u32 strtoul(const char*, char**, int);
int _fltused = 1;
void* memcpy(void* d, const void* s, u64 n) { u8* p = (u8*)d; const u8* q = (const u8*)s; while (n--) *p++ = *q++; return d; }
void* memset(void* d, int v, u64 n) { u8* p = (u8*)d; while (n--) *p++ = (u8)v; return d; }
}
void* operator new(size_t_ n) { return malloc(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, size_t_) noexcept { free(p); }
class type_info {
public:
    virtual ~type_info();
    IMPORT bool operator==(const type_info&) const;
    IMPORT const char* _name_internal_method(struct __type_info_node*) const;
    void* data; char raw[1];
};
namespace std { using ::type_info; class IMPORT exception { public: exception(const char* const&); exception(const exception&); virtual ~exception(); virtual const char* what() const; private: const char* text; bool owned; }; }
IMPORT void __ExceptionPtrCreate(void*); IMPORT void __ExceptionPtrDestroy(void*); IMPORT void __ExceptionPtrCopy(void*, const void*); IMPORT void __ExceptionPtrCurrentException(void*); IMPORT void __ExceptionPtrRethrow(const void*);

static HANDLE report;
static void line(const char* format, s64 a = 0, s64 b = 0) {
    char t[256]; u32 w;
    int n = sprintf_s(t, 256, format, a, b);
    t[n++] = '\r'; t[n++] = '\n';
    WriteFile(report, t, (u32)n, &w, 0);
}
static int alive;
struct Counter { int id; Counter(int i) : id(i) { ++alive; } Counter(const Counter& o) : id(o.id) { ++alive; } ~Counter() { --alive; } };
struct alignas(8) Kept { u8 bytes[16]; };
