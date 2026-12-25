// cxx.exe: C++ without a runtime of its own, on msvcr110.dll: exceptions that cross the library's functions (qsort), rethrown and kept for another thread,
// dynamic_cast, typeid, text. The same program runs on Windows with the real library.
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
struct Problem : std::exception { int code; Counter counter; Problem(const char* s, int c) : std::exception(s), code(c), counter(c) {} };
struct Shape { virtual ~Shape() {} virtual int area() const { return 0; } };
struct Named { virtual const char* name() const { return "named"; } };
struct Square : Shape, Named { int side; Square(int s) : side(s) {} int area() const override { return side * side; } const char* name() const override { return "square"; } };
struct Circle : Shape { int area() const override { return 3; } };

static int calls;
static int compare(const void* a, const void* b) {
    Counter here(1);
    if (++calls == 7) throw Problem("in the middle of qsort", calls);
    return *(const int*)a - *(const int*)b;
}
static __declspec(noinline) int sorted(int n) {
    int v[40];
    Counter c(2);
    for (int i = 0; i < n; ++i) v[i] = (i * 7919) % 101;
    calls = 0;
    qsort(v, (u64)n, 4, compare);
    for (int i = 1; i < n; ++i) if (v[i - 1] > v[i]) return -1;
    return calls;
}
static __declspec(noinline) void again(int depth) {
    Counter c(depth);
    try { if (depth == 0) throw 42; again(depth - 1); }
    catch (int& v) { v += depth; throw; }
}
struct alignas(8) Kept { u8 bytes[16]; };
static Kept kept;
static u32 other_thread(void*) {
    int seen = 0;
    try { __ExceptionPtrRethrow(&kept); }
    catch (const Problem& p) { seen = p.code; line("other thread: %s, alive %lld", (s64)p.what(), alive); }
    catch (...) { seen = -1; }
    return (u32)seen;
}
static __declspec(noinline) Shape* make(int i) { return i & 1 ? (Shape*)new Square(i) : new Circle; }

extern "C" u32 cxx_entry(void) {
    report = CreateFileA("report.txt", 0x40000000, 0, 0, 2, 0x80, 0);
    if (report == (HANDLE)-1) return 1;
    line("sorted %lld", sorted(4));
    try { line("sorted %lld", sorted(40)); }
    catch (const std::exception& e) {
        const Problem* p = dynamic_cast<const Problem*>(&e);
        line("caught %s, code %lld", (s64)e.what(), p ? p->code : -1);
        line("type %s, alive %lld", (s64)typeid(e)._name_internal_method((__type_info_node*)&kept), alive);
    }
    line("alive %lld", alive);
    try { again(5); } catch (int v) { line("rethrown %lld, alive %lld", v, alive); }
    try { try { throw Problem("first", 1); } catch (Problem& p) { line("changing %s", (s64)p.what()); throw Problem("second", 2); } }
    catch (const Problem& p) { line("then %s %lld", (s64)p.what(), p.code); }
    line("alive %lld", alive);

    __ExceptionPtrCreate(&kept);
    try { throw Problem("kept for later", 77); } catch (...) { __ExceptionPtrCurrentException(&kept); }
    line("kept, alive %lld", alive);
    Kept copy;
    __ExceptionPtrCopy(&copy, &kept);
    HANDLE thread = CreateThread(0, 0, other_thread, 0, 0, 0);
    WaitForSingleObject(thread, 0xFFFFFFFF);
    u32 code = 0;
    GetExitCodeThread(thread, &code);
    line("thread %lld", code);
    __ExceptionPtrDestroy(&kept);
    line("one left, alive %lld", alive);
    __ExceptionPtrDestroy(&copy);
    line("alive %lld", alive);

    int area = 0, squares = 0, names = 0;
    for (int i = 0; i < 20; ++i) {
        Shape* s = make(i);
        area += s->area();
        if (Square* q = dynamic_cast<Square*>(s)) squares += q->side;
        if (Named* n = dynamic_cast<Named*>(s)) names += n->name()[0] == 's' && dynamic_cast<Shape*>(n) == s;
        squares += typeid(*s) == typeid(Circle) ? 1000 : 0;
        delete s;
    }
    line("area %lld, squares %lld", area, squares);
    line("names %lld, %lld", names, strtoul("0x20", 0, 0));
    line("end");
    CloseHandle(report);
    return 45;
}
