// thrown.exe: the program catches what the libraries throw themselves (std::length_error of msvcp110.dll, the exceptions of vccorlib110.dll): by their type, by
// a base, by value, again, in another thread. The same program runs on Windows with the real libraries.
#include "shared.h"

namespace std {                                             // classes: the decorated name of a type says it
class logic_error : public exception { public: virtual ~logic_error(); };
class length_error : public logic_error { public: virtual ~length_error(); };
class out_of_range : public logic_error { public: virtual ~out_of_range(); };
class invalid_argument : public logic_error { public: virtual ~invalid_argument(); };
class bad_alloc : public exception { public: virtual ~bad_alloc(); };
class bad_function_call : public exception { public: virtual ~bad_function_call(); };
IMPORT void _Xlength_error(const char*); IMPORT void _Xout_of_range(const char*); IMPORT void _Xinvalid_argument(const char*); IMPORT void _Xbad_alloc(); IMPORT void _Xbad_function_call();
}
IMPORT void __stdcall __abi_WinRTraiseOutOfMemoryException(); IMPORT void __stdcall __abi_WinRTraiseInvalidArgumentException();

static Kept kept;
static __declspec(noinline) void raise(int which) {
    Counter c(which);
    switch (which) {
        case 0: std::_Xlength_error("too long"); break;
        case 1: std::_Xout_of_range("too far"); break;
        case 2: std::_Xinvalid_argument("not that"); break;
        case 3: std::_Xbad_alloc(); break;
        case 4: std::_Xbad_function_call(); break;
        case 5: __abi_WinRTraiseOutOfMemoryException(); break;
        case 6: __abi_WinRTraiseInvalidArgumentException(); break;
    }
    line("not thrown");
}
static __declspec(noinline) int by_type(int which) {
    Counter c(0);
    try { raise(which); }
    catch (const std::length_error& e) { line("length_error: %s, alive %lld", (s64)e.what(), alive); return 1; }
    catch (const std::logic_error& e) { line("logic_error: %s, alive %lld", (s64)e.what(), alive); return 2; }
    catch (const std::bad_alloc& e) { line("bad_alloc: %s, alive %lld", (s64)e.what(), alive); return 3; }
    catch (const std::exception& e) { line("exception: %s, alive %lld", (s64)e.what(), alive); return 4; }
    catch (...) { line("something else, alive %lld", alive); return 5; }
    return 0;
}
static __declspec(noinline) void as_exception(int which) {
    try { raise(which); }
    catch (const std::exception& e) {
        line("%s is a logic_error: %lld", (s64)typeid(e)._name_internal_method((__type_info_node*)&kept), dynamic_cast<const std::logic_error*>(&e) != 0);
        line("the same type %lld, an out_of_range %lld", typeid(e) == typeid(std::length_error), dynamic_cast<const std::out_of_range*>(&e) != 0);
    }
}
static __declspec(noinline) void through(int which) {       // a frame that looks at it and lets it go on
    Counter c(9);
    try { raise(which); }
    catch (const std::logic_error& e) { line("on its way: %s", (s64)e.what()); throw; }
}
static u32 other_thread(void*) {
    try { __ExceptionPtrRethrow(&kept); }
    catch (const std::out_of_range& e) { line("other thread: %s", (s64)e.what()); return 7; }
    catch (...) { return 8; }
    return 9;
}

extern "C" u32 thrown_entry(void) {
    report = CreateFileA("report.txt", 0x40000000, 0, 0, 2, 0x80, 0);
    if (report == (HANDLE)-1) return 1;
    for (int i = 0; i < 7; ++i) line("%lld: %lld", i, by_type(i));
    for (int i = 0; i < 5; ++i) as_exception(i);
    try { raise(1); } catch (std::exception e) { line("by value: %s", (s64)e.what()); }
    try { through(1); } catch (const std::out_of_range& e) { line("in the end: %s, alive %lld", (s64)e.what(), alive); }
    try { through(4); } catch (const std::exception& e) { line("not seen: %s, alive %lld", (s64)e.what(), alive); }
    try { try { raise(2); } catch (const std::invalid_argument&) { raise(0); } } catch (const std::logic_error& e) { line("another one: %s, alive %lld", (s64)e.what(), alive); }
    try { try { raise(5); } catch (...) { throw; } } catch (...) { line("again, alive %lld", alive); }

    __ExceptionPtrCreate(&kept);
    try { raise(1); } catch (...) { __ExceptionPtrCurrentException(&kept); }
    HANDLE thread = CreateThread(0, 0, other_thread, 0, 0, 0);
    WaitForSingleObject(thread, 0xFFFFFFFF);
    u32 code = 0;
    GetExitCodeThread(thread, &code);
    line("thread %lld, alive %lld", code, alive);
    __ExceptionPtrDestroy(&kept);
    int caught = 0;
    for (int i = 0; i < 2000; ++i) try { raise(i % 5); } catch (const std::exception&) { ++caught; }
    line("%lld times, alive %lld", caught, alive);
    line("end");
    CloseHandle(report);
    return 46;
}
