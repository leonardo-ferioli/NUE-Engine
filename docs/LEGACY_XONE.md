# legacy_xone: the Xbox One system for a recompiled title

`src/legacy/xone` runs the system side of an Xbox One title whose x86-64 code was translated to C++: it loads the title's image, gives its imports an
implementation on NUE, and runs its threads. No x86 code is ever executed, so the same port runs on Windows, Linux and Android ARM64.

Build it with `-DNUE_WITH_LEGACY_XONE=ON` (64-bit hosts) and link `nue::legacy_xone`. Graphics (`d3d11_x`, `xg_x`) are another module, `src/legacy/d3d11x`.

## The bridge

A guest pointer is a host pointer. A guest function is `void f(X64Context&)` with the Windows x64 calling convention. One table per process says what an
address means (`include/nue_legacy/xone/bridge.hpp`):

| To | Use |
|---|---|
| give a host function an address the guest can call | `uint64_t a = host<&my_function>("name")` |
| read its arguments and return its result | nothing: `host` generates it from the C++ signature |
| call the guest | `call_guest<int>(c, callback, a, b)` |
| get the context of the thread that is running | `current()`, or a first parameter `X64Context& c` in the host function |
| read `...` arguments | `VarArgs args(c, fixed); args.get<int>()` |
| make a COM object | `Object<Self, Interface<A>, Interface<B>>` and `vtable<...>()` (`com.hpp`) |
| publish a library | `add_library("name.dll", table, count)` (`library.hpp`) |

Types have the size Windows gives them: `long` is `int32_t`, `wchar_t` is `char16_t`, `size_t` is `uint64_t`. A structure of 1, 2, 4 or 8 bytes is passed and
returned by value; a larger one is a pointer, and a function that returns one takes that pointer as its first argument (second in a method).

```cpp
#include "nue_legacy/xone/com.hpp"
#include "nue_legacy/xone/library.hpp"
using namespace nue::legacy::xone;

struct ICounter;                                                            // only a name
class Counter final : public Object<Counter, Interface<ICounter>> {
public:
    static constexpr Guid kIids[] = {{0x11111111, 2, 3, {4, 5, 6, 7, 8, 9, 10, 11}}};       // one per interface, in order
    explicit Counter(int start) : value_(start) {
        Interface<ICounter>::vtable = nue::legacy::xone::vtable_named<Interface<ICounter>, NUE_XONE_IUNKNOWN(Counter), &Counter::Add, &Counter::Visit>("ICounter");
    }
    int32_t Add(int32_t n) { return value_ += n; }
    HResult Visit(X64Context& c, uint64_t callback, void* user) { return call_guest<HResult>(c, callback, user, value_); }
private:
    int32_t value_;
};
HResult CreateCounter(int32_t start, void** out) { *out = make<Counter>(start)->guest(); return S_Ok; }

static const Export kExports[] = {NUE_XONE_EXPORT("counter.dll", CreateCounter)};
void add_counter() { add_library("counter.dll", kExports, std::size(kExports)); }       // before load_image
```

`tests/legacy/xone/test_bridge.cpp` runs this class. An import that nobody provides gets an address too: the title loads, and stops with
`xone: library.dll!Function is not implemented (called from title.exe+1234)` if it ever calls it.

A file that includes the generated code includes `x64_context.h` **before** any header of this layer; `NUE_XONE_CHECK_CONTEXT();` once in the host program
checks that the two describe the same structure.
