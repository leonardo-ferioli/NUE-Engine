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

## The host program

The program that links the generated code gives it four functions and gives the layer its exception handling. `tests/legacy/xone/title/recompiled.cpp` is a
complete one.

```cpp
void x64_call(X64Context& c, u64 target) { xone::bridge::call(c, target); }
void x64_trap(X64Context& c, u64 address, const char* why) { xone::trap(c, address, why); }
void x64_cpuid(X64Context& c) { xone::cpuid(c); }                       // the console's processor: AVX, F16C and BMI1, neither AVX2 nor FMA
u64 x64_rdtsc() { return xone::rdtsc(); }                                // 1.75 GHz

xone::configure(config);                                                // drives, package, user, context_size = sizeof(X64Context)
xone::set_guest_call(&x64_call_guest, &x64_start_guest);                // every entry into the guest, so that exceptions can cross host functions
xone::set_exception_hooks({&x64_cxx_throw, &current_exception});        // _CxxThrowException and std::exception_ptr
xone::set_raise_hook(&raise);                                           // RaiseException
const xone::Image* dll = xone::load_image_file("data:Library.dll", {...}, &error);       // the title's libraries first, then the program
const xone::Image* title = xone::load_image_file("data:title.exe", {...}, &error);
xone::start_title(*title);                                              // its own thread
while (!xone::wait_title(0, &code)) pump_events();
```

The loader maps the sections, applies the relocations, binds the imports (delay-loaded ones too), gives each thread its thread-local storage and runs its
callbacks, and finds the unwind entry of an address. The code of the image is never run; it stays because programs keep constants and jump tables next to it.

`override_import` replaces one function; `bridge::set_trace(true)` logs every call to a host function. A guest thread is a host thread with its own guest
stack, thread block and context, and a fiber has its own stack and context. Files go through NUE's virtual file system, one root per drive letter (`SystemConfig::drives`);
a drive given as a native path gets a root of its own, so that names ignore case on every system.

### Rules for a host function that calls the guest

- Always `call_guest` (a COM method: `call_method`); never the recompiled function itself. `start_guest` only for the first function of a thread or fiber.
- An exception of the title crosses the host function as a C++ exception. Keep locks and buffers in objects that release themselves, no `noexcept`, and no
  `catch (...)` that does not throw again. The end of a thread (`ExitThread`) passes the same way.
- `c.r[RSP]` points to the return address while the function runs; the bridge removes it afterwards.
- What the guest may touch at the same time uses acquire and release at least. The guest's pages are 4 KiB, and the host's may be larger: ask `nue_vm_get_info`.

## Tests

`ctest -R legacy_xone`. Those called `*_windows` run one script twice, on the layer and on the real library of this Windows, and compare the results line by
line; they need `msvcr110.dll` (Visual C++ 2012 redistributable) for the C runtime and are skipped without it.

| Option | For |
|---|---|
| `NUE_XONE_CLANG`, `NUE_XONE_LLD` | `clang` and `lld-link`: they make the test programs (x86-64 PE files) on any host |
| `NUE_XONE_RECOMPILER` | path of `x64recomp.py`, which is not part of NUE: recompiles those programs and runs them from their entry point; their reports must equal what the same sources write on Windows |

`python tests/legacy/xone/run_arm64.py <Windows build> <Android arm64 build>` runs all of them on ARM64, in a container (Docker with arm64 emulation): the
Windows programs first write what the real libraries answer, and the ARM64 ones are compared with that. By hand: `NUE_XONE_RECORD=<folder>` on Windows and
`NUE_XONE_RECORDED=<folder>` elsewhere; without it the `*_windows` tests are skipped there.

`nue_xone_imports <program or DLL>...` prints what a title imports and what the layer has of it. The table at the end of this page is its output.

## Differences with the console

- `SuspendThread` takes effect when the thread next calls the system, not at once.
- `GetThreadTimes` reports everything as user time. Affinity is kept and reported, and applied to this machine only with `forward_affinity`.
- There is one kind of memory: the bits of `VirtualAlloc` and `XMemAlloc` that choose one are accepted. `VirtualQuery` does not list images and stacks. The
  layout of `TitleMemoryStatus` comes from public descriptions and has not been confirmed with a title.
- Sharing of files is checked among the title's own handles. Found files have the time of their last write as time of creation and access. `CopyFile2` calls
  no progress routine.
- There is no "best fit" conversion to code page 1252, and the C runtime has only the "C" locale.
- The last of 17 digits, or the last bit, of a real number written or read may differ (27 of some 52,000 results compared); that of `sin`, `pow` and so on is
  the host's.
- On a host with pages larger than 4 KiB, a page has the most permissive protection of the guest pages inside it.
- The sign of a NaN that an operation makes is the processor's: negative on x86, positive on ARM.
- `std::bad_cast`, `std::bad_alloc` and the other exceptions that the runtime library itself throws stop the program: only recompiled code has types that can be
  thrown.

## C++ runtime: proposal

`msvcr110` is written here from public documentation and compared function by function with the real one. Missing: `msvcp110` (streams, locales,
`std::_Xlength_error` and the like, the concurrent queue), `vccorlib110` (C++/CX: `Platform::Object`, boxing, events) and the task scheduler inside `msvcr110`.
Two ways to provide them:

| | A. Written here (proposed) | B. The user's own DLLs, recompiled |
|---|---|---|
| Work | the 185 + 57 functions a large title uses, with the object layouts of Visual C++ 2012 | little code; the DLLs need more of `kernel32` than titles do |
| Speed, debugging | host code; the bridge converts at each call | recompiled code like the title's |
| Licence | our own code. Microsoft's published STL (Apache 2.0 with LLVM exception) can be used as a reference or in part, with its notice in a `THIRD_PARTY` file | generated C++ is a derived work of Microsoft's binaries: every user has to make it from a copy of their own, and neither it nor a program built with it can be given to others |
| Risk | the published STL is newer than 2012: every layout has to be checked against the DLL | the desktop's DLLs may differ from the console's |

A is proposed because a port built with B could not be distributed. B is still useful as a private reference to compare with. In both, Microsoft's libraries are neither
in the repository nor next to the port. The exceptions of `msvcp110` need the hook that is missing in the list above: a way for the layer to throw a type of its own.

## Not covered yet

- `msvcp110`, `vccorlib110` and the task scheduler (`Concurrency::task`), as said above.
- The Windows Runtime: activation of classes, application life cycle, package, users, controllers, connected storage, asynchronous operations. `combase` has
  the strings and COM's own functions; `SystemConfig` already has the fields for the user, the package and the saves, and nothing reads them.
- Network (`ws2_32`) and audio (`mmdevapi`, `acphal`, `mfplat`, `mfreadwrite`).
- Graphics are another module's (`d3d11_x`, `xg_x`).
- The tests run on ARM64 in a container under emulation (below), not yet on a device, and not on one with 16 KiB pages: those are only simulated on Windows.
  A Linux build with a desktop toolchain has not been made.

## Imports of a large title

What Forza Horizon 2 (the program and the Xbox Live library that comes with it) imports. *Done*: does what the console's does, within the notes. *Accepted*: answers
what a title expects and does nothing. *Missing*: the title loads, and stops with the function's name if it calls it.

| Library | Done | Accepted | Missing |
|---|---|---|---|
| `acphal.dll` | 0 | 0 | 9 |
| `bcrypt.dll` | 1 | 0 | 0 |
| `combase.dll` | 21 | 0 | 0 |
| `d3d11_x.dll` | 0 | 0 | 3 |
| `etwplus.dll` | 0 | 4 | 0 |
| `kernelx.dll` | 111 | 2 | 0 |
| `mfplat.dll` | 0 | 0 | 4 |
| `mfreadwrite.dll` | 0 | 0 | 1 |
| `mmdevapi.dll` | 0 | 0 | 2 |
| `msvcp110.dll` | 0 | 0 | 185 |
| `msvcr110.dll` | 185 | 11 | 10 |
| `vccorlib110.dll` | 0 | 0 | 68 |
| `ws2_32.dll` | 0 | 0 | 45 |
| `xg_x.dll` | 0 | 0 | 7 |

Total: 318 done, 17 accepted, 334 missing.

### `acphal.dll`: 0 done, 0 accepted, 9 missing

| Function | State | Notes |
|---|---|---|
| `AcpHalAllocateShapeContexts` | missing | |
| `AcpHalCreate` | missing | |
| `AcpHalReleaseShapeContexts` | missing | |
| `ApuAlloc` | missing | |
| `ApuCreateHeap` | missing | |
| `ApuFree` | missing | |
| `ApuIsVirtualAddressValid` | missing | |
| `ApuMapApuAddress` | missing | |
| `ApuMapVirtualAddress` | missing | |

### `bcrypt.dll`: 1 done, 0 accepted, 0 missing

| Function | State | Notes |
|---|---|---|
| `BCryptGenRandom` | done | |

### `combase.dll`: 21 done, 0 accepted, 0 missing

| Function | State | Notes |
|---|---|---|
| `CoCreateFreeThreadedMarshaler` | done | |
| `CoCreateGuid` | done | |
| `CoCreateInstance` | done | the classes the layer's parts add (add_com_class); others are "not registered" |
| `CoGetApartmentType` | done | always the free-threaded apartment |
| `CoGetContextToken` | done | |
| `CoGetInterfaceAndReleaseStream` | done | |
| `CoGetObjectContext` | done | |
| `CoInitializeEx` | done | |
| `CoMarshalInterThreadInterfaceInStream` | done | the interface itself |
| `CoTaskMemAlloc` | done | |
| `CoTaskMemFree` | done | |
| `CreateStreamOnHGlobal` | done | only with new memory |
| `WindowsCompareStringOrdinal` | done | |
| `WindowsConcatString` | done | |
| `WindowsCreateString` | done | |
| `WindowsCreateStringReference` | done | |
| `WindowsDeleteString` | done | |
| `WindowsDuplicateString` | done | |
| `WindowsGetStringLen` | done | |
| `WindowsGetStringRawBuffer` | done | |
| `WindowsIsStringEmpty` | done | |

### `d3d11_x.dll`: 0 done, 0 accepted, 3 missing

| Function | State | Notes |
|---|---|---|
| `D3D11XCreateDeviceX` | missing | |
| `D3DMapEsramMemory` | missing | |
| `DXGIXPresentArray` | missing | |

### `etwplus.dll`: 0 done, 4 accepted, 0 missing

| Function | State | Notes |
|---|---|---|
| `EtxEventWrite` | accepted | no event leaves the program |
| `EtxFillCommonFields_v7` | accepted | |
| `EtxRegister` | accepted | no event leaves the program |
| `EtxUnregister` | accepted | |

### `kernelx.dll`: 111 done, 2 accepted, 0 missing

| Function | State | Notes |
|---|---|---|
| `AcquireSRWLockExclusive` | done | |
| `CloseHandle` | done | |
| `CompareFileTime` | done | |
| `ConvertFiberToThread` | done | |
| `ConvertThreadToFiber` | done | |
| `CopyFile2` | done | without progress routine |
| `CreateDirectoryA` | done | |
| `CreateDirectoryW` | done | |
| `CreateEventA` | done | |
| `CreateEventExW` | done | |
| `CreateEventW` | done | |
| `CreateFiber` | done | |
| `CreateFile2` | done | |
| `CreateFileA` | done | |
| `CreateFileW` | done | no caching flags; sharing is checked between the title's own handles |
| `CreateIoCompletionPort` | done | |
| `CreateMutexA` | done | |
| `CreateMutexW` | done | |
| `CreateSemaphoreExW` | done | |
| `CreateThread` | done | |
| `DebugBreak` | done | stops the program |
| `DecodePointer` | done | |
| `DeleteCriticalSection` | done | |
| `DeleteFiber` | done | |
| `DeleteFileA` | done | |
| `DeleteFileW` | done | |
| `DisableThreadLibraryCalls` | done | |
| `EncodePointer` | done | |
| `EnterCriticalSection` | done | |
| `FileTimeToLocalFileTime` | done | |
| `FileTimeToSystemTime` | done | |
| `FindClose` | done | |
| `FindFirstFileExA` | done | |
| `FindNextFileA` | done | |
| `FlushFileBuffers` | done | |
| `FreeLibrary` | done | |
| `GetCurrentProcess` | done | |
| `GetCurrentThread` | done | |
| `GetCurrentThreadId` | done | |
| `GetDiskFreeSpaceExW` | done | |
| `GetExitCodeThread` | done | |
| `GetFileAttributesExA` | done | |
| `GetFileAttributesExW` | done | |
| `GetFileInformationByHandleEx` | done | |
| `GetFileSizeEx` | done | |
| `GetLastError` | done | |
| `GetOverlappedResultEx` | done | |
| `GetProcAddress` | done | |
| `GetProcessAffinityMask` | done | |
| `GetProcessHeap` | done | |
| `GetQueuedCompletionStatus` | done | |
| `GetSystemTime` | done | |
| `GetSystemTimeAsFileTime` | done | |
| `GetThreadPriority` | done | |
| `GetThreadTimes` | done | all the time is reported as user time |
| `GetTickCount` | done | |
| `GetTickCount64` | done | |
| `GetUserDefaultLocaleName` | done | |
| `HeapAlloc` | done | |
| `HeapFree` | done | |
| `InitializeCriticalSection` | done | |
| `InitializeCriticalSectionAndSpinCount` | done | |
| `InitializeCriticalSectionEx` | done | |
| `LeaveCriticalSection` | done | |
| `LoadLibraryExW` | done | images already loaded and the layer's own libraries |
| `LoadLibraryW` | done | |
| `LocaleNameToLCID` | done | |
| `MoveFileExW` | done | |
| `MultiByteToWideChar` | done | |
| `OpenThread` | done | |
| `OutputDebugStringA` | done | |
| `OutputDebugStringW` | done | |
| `PostQueuedCompletionStatus` | done | |
| `QueryPerformanceCounter` | done | |
| `QueryPerformanceFrequency` | done | |
| `RaiseException` | done | names threads; the search for a handler is the host program's (set_raise_hook) |
| `ReadFile` | done | |
| `ReleaseMutex` | done | |
| `ReleaseSRWLockExclusive` | done | |
| `ReleaseSemaphore` | done | |
| `RemoveDirectoryA` | done | |
| `ResetEvent` | done | |
| `ResumeThread` | done | |
| `SetEndOfFile` | done | |
| `SetEvent` | done | |
| `SetFilePointer` | done | |
| `SetFilePointerEx` | done | |
| `SetProcessAffinityMask` | accepted | checked and not used |
| `SetThreadAffinityMask` | done | kept; applied to this machine only with SystemConfig::forward_affinity |
| `SetThreadIdealProcessorEx` | accepted | a hint; checked and not used |
| `SetThreadPriority` | done | |
| `Sleep` | done | |
| `SleepEx` | done | |
| `SuspendThread` | done | takes effect at the next call of the thread to the system |
| `SwitchToFiber` | done | |
| `SwitchToThread` | done | |
| `SystemTimeToFileTime` | done | |
| `TitleMemoryStatus` | done | layout from public descriptions; not confirmed with a title |
| `TlsAlloc` | done | |
| `TryEnterCriticalSection` | done | |
| `VirtualAlloc` | done | graphics and large page bits are accepted; there is one kind of memory |
| `VirtualFree` | done | |
| `WaitForMultipleObjects` | done | |
| `WaitForMultipleObjectsEx` | done | |
| `WaitForSingleObject` | done | |
| `WaitForSingleObjectEx` | done | |
| `WideCharToMultiByte` | done | no "best fit" conversion to code page 1252 |
| `WriteFile` | done | |
| `XMemAlloc` | done | |
| `XMemAllocDefault` | done | |
| `XMemFree` | done | |
| `XMemFreeDefault` | done | |
| `XMemSetAllocationHooks` | done | |

### `mfplat.dll`: 0 done, 0 accepted, 4 missing

| Function | State | Notes |
|---|---|---|
| `MFCreateMediaType` | missing | |
| `MFInitMediaTypeFromWaveFormatEx` | missing | |
| `MFShutdown` | missing | |
| `MFStartup` | missing | |

### `mfreadwrite.dll`: 0 done, 0 accepted, 1 missing

| Function | State | Notes |
|---|---|---|
| `MFCreateSourceReaderFromURL` | missing | |

### `mmdevapi.dll`: 0 done, 0 accepted, 2 missing

| Function | State | Notes |
|---|---|---|
| `ActivateAudioInterfaceAsync` | missing | |
| `SetWasapiThreadAffinityMask` | missing | |

### `msvcp110.dll`: 0 done, 0 accepted, 185 missing

| Function | State | Notes |
|---|---|---|
| `??0?$basic_ios@DU?$char_traits@D@std@@@std@@IEAA@XZ` | missing | |
| `??0?$basic_ios@_WU?$char_traits@_W@std@@@std@@IEAA@XZ` | missing | |
| `??0?$basic_iostream@DU?$char_traits@D@std@@@std@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@@Z` | missing | |
| `??0?$basic_iostream@_WU?$char_traits@_W@std@@@std@@QEAA@PEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@1@@Z` | missing | |
| `??0?$basic_istream@DU?$char_traits@D@std@@@std@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@_N@Z` | missing | |
| `??0?$basic_istream@_WU?$char_traits@_W@std@@@std@@QEAA@PEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@1@_N@Z` | missing | |
| `??0?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@_N@Z` | missing | |
| `??0?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAA@PEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@1@_N@Z` | missing | |
| `??0?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAA@XZ` | missing | |
| `??0?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEAA@XZ` | missing | |
| `??0?$codecvt@_WDH@std@@QEAA@_K@Z` | missing | |
| `??0_Concurrent_queue_base_v4@details@Concurrency@@IEAA@_K@Z` | missing | |
| `??0_Container_base12@std@@QEAA@XZ` | missing | |
| `??0_Locinfo@std@@QEAA@PEBD@Z` | missing | |
| `??0_Lockit@std@@QEAA@H@Z` | missing | |
| `??0facet@locale@std@@IEAA@_K@Z` | missing | |
| `??1?$basic_ios@DU?$char_traits@D@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_ios@_WU?$char_traits@_W@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_iostream@DU?$char_traits@D@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_iostream@_WU?$char_traits@_W@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_istream@DU?$char_traits@D@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_istream@_WU?$char_traits@_W@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_ostream@DU?$char_traits@D@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_ostream@_WU?$char_traits@_W@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAA@XZ` | missing | |
| `??1?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@UEAA@XZ` | missing | |
| `??1_Concurrent_queue_base_v4@details@Concurrency@@MEAA@XZ` | missing | |
| `??1_Container_base12@std@@QEAA@XZ` | missing | |
| `??1_Locinfo@std@@QEAA@XZ` | missing | |
| `??1_Lockit@std@@QEAA@XZ` | missing | |
| `??4?$_Yarn@D@std@@QEAAAEAV01@PEBD@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAF@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAG@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAH@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAI@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAJ@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAK@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAM@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEAN@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEA_J@Z` | missing | |
| `??5?$basic_istream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@AEA_K@Z` | missing | |
| `??5?$basic_istream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@AEAH@Z` | missing | |
| `??5?$basic_istream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@AEAN@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@F@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@G@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@H@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@I@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@J@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@K@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@M@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@N@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@P6AAEAVios_base@1@AEAV21@@Z@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@_J@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@_K@Z` | missing | |
| `??6?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV01@_N@Z` | missing | |
| `??6?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@H@Z` | missing | |
| `??6?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@N@Z` | missing | |
| `??6?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV01@_K@Z` | missing | |
| `??Bid@locale@std@@QEAA_KXZ` | missing | |
| `??_7?$basic_ios@DU?$char_traits@D@std@@@std@@6B@` | missing | |
| `??_7?$basic_ios@_WU?$char_traits@_W@std@@@std@@6B@` | missing | |
| `??_7?$basic_ostream@DU?$char_traits@D@std@@@std@@6B@` | missing | |
| `??_7?$codecvt@_WDH@std@@6B@` | missing | |
| `??_7_Facet_base@std@@6B@` | missing | |
| `??_7codecvt_base@std@@6B@` | missing | |
| `??_7facet@locale@std@@6B@` | missing | |
| `??_7ios_base@std@@6B@` | missing | |
| `?_1@placeholders@std@@3V?$_Ph@$00@2@A` | missing | |
| `?_2@placeholders@std@@3V?$_Ph@$01@2@A` | missing | |
| `?_Add_vtordisp1@?$basic_ios@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp1@?$basic_ios@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp1@?$basic_istream@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp1@?$basic_istream@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp2@?$basic_ios@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp2@?$basic_ios@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp2@?$basic_ostream@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Add_vtordisp2@?$basic_ostream@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_BADOFF@std@@3_JB` | missing | |
| `?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ` | missing | |
| `?_GetNextAsyncId@details@Concurrency@@YAIXZ` | missing | |
| `?_Getcat@?$codecvt@_WDH@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z` | missing | |
| `?_Getcat@?$ctype@D@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z` | missing | |
| `?_Getcat@?$ctype@_W@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z` | missing | |
| `?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ` | missing | |
| `?_Incref@facet@locale@std@@UEAAXXZ` | missing | |
| `?_Init@locale@std@@CAPEAV_Locimp@12@_N@Z` | missing | |
| `?_Internal_empty@_Concurrent_queue_base_v4@details@Concurrency@@IEBA_NXZ` | missing | |
| `?_Internal_finish_clear@_Concurrent_queue_base_v4@details@Concurrency@@IEAAXXZ` | missing | |
| `?_Internal_move_push@_Concurrent_queue_base_v4@details@Concurrency@@IEAAXPEAX@Z` | missing | |
| `?_Internal_pop_if_present@_Concurrent_queue_base_v4@details@Concurrency@@IEAA_NPEAX@Z` | missing | |
| `?_Internal_push@_Concurrent_queue_base_v4@details@Concurrency@@IEAAXPEBX@Z` | missing | |
| `?_Internal_throw_exception@_Concurrent_queue_base_v4@details@Concurrency@@IEBAXXZ` | missing | |
| `?_Ios_base_dtor@ios_base@std@@CAXPEAV12@@Z` | missing | |
| `?_Ipfx@?$basic_istream@DU?$char_traits@D@std@@@std@@QEAA_N_N@Z` | missing | |
| `?_Ipfx@?$basic_istream@_WU?$char_traits@_W@std@@@std@@QEAA_N_N@Z` | missing | |
| `?_Locimp_Addfac@_Locimp@locale@std@@CAXPEAV123@PEAVfacet@23@_K@Z` | missing | |
| `?_Lock@?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Lock@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_New_Locimp@_Locimp@locale@std@@CAPEAV123@AEBV123@@Z` | missing | |
| `?_Orphan_all@_Container_base0@std@@QEAAXXZ` | missing | |
| `?_Orphan_all@_Container_base12@std@@QEAAXXZ` | missing | |
| `?_Osfx@?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAXXZ` | missing | |
| `?_Osfx@?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAXXZ` | missing | |
| `?_Pninc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAAPEADXZ` | missing | |
| `?_Pninc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEAAPEA_WXZ` | missing | |
| `?_Swap_all@_Container_base0@std@@QEAAXAEAU12@@Z` | missing | |
| `?_Swap_all@_Container_base12@std@@QEAAXAEAU12@@Z` | missing | |
| `?_Syserror_map@std@@YAPEBDH@Z` | missing | |
| `?_Unlock@?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAAXXZ` | missing | |
| `?_Unlock@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@UEAAXXZ` | missing | |
| `?_Winerror_map@std@@YAPEBDH@Z` | missing | |
| `?_XLgamma@std@@YANN@Z` | missing | |
| `?_Xbad_alloc@std@@YAXXZ` | missing | |
| `?_Xbad_function_call@std@@YAXXZ` | missing | |
| `?_Xinvalid_argument@std@@YAXPEBD@Z` | missing | |
| `?_Xlength_error@std@@YAXPEBD@Z` | missing | |
| `?_Xout_of_range@std@@YAXPEBD@Z` | missing | |
| `?_Xoverflow_error@std@@YAXPEBD@Z` | missing | |
| `?_Xregex_error@std@@YAXW4error_type@regex_constants@1@@Z` | missing | |
| `?clear@?$basic_ios@DU?$char_traits@D@std@@@std@@QEAAXH_N@Z` | missing | |
| `?cout@std@@3V?$basic_ostream@DU?$char_traits@D@std@@@1@A` | missing | |
| `?eback@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEBAPEADXZ` | missing | |
| `?egptr@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEBAPEADXZ` | missing | |
| `?epptr@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEBAPEADXZ` | missing | |
| `?flags@ios_base@std@@QEBAHXZ` | missing | |
| `?flush@?$basic_ostream@DU?$char_traits@D@std@@@std@@QEAAAEAV12@XZ` | missing | |
| `?flush@?$basic_ostream@_WU?$char_traits@_W@std@@@std@@QEAAAEAV12@XZ` | missing | |
| `?getloc@ios_base@std@@QEBA?AVlocale@2@XZ` | missing | |
| `?id@?$codecvt@_WDH@std@@2V0locale@2@A` | missing | |
| `?id@?$collate@D@std@@2V0locale@2@A` | missing | |
| `?id@?$collate@_W@std@@2V0locale@2@A` | missing | |
| `?id@?$ctype@D@std@@2V0locale@2@A` | missing | |
| `?id@?$ctype@_W@std@@2V0locale@2@A` | missing | |
| `?imbue@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAAXAEBVlocale@2@@Z` | missing | |
| `?imbue@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAAXAEBVlocale@2@@Z` | missing | |
| `?is@?$ctype@_W@std@@QEBA_NF_W@Z` | missing | |
| `?out@?$codecvt@_WDH@std@@QEBAHAEAHPEB_W1AEAPEB_WPEAD3AEAPEAD@Z` | missing | |
| `?pptr@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEBAPEADXZ` | missing | |
| `?pptr@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEBAPEA_WXZ` | missing | |
| `?rdbuf@?$basic_ios@_WU?$char_traits@_W@std@@@std@@QEBAPEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@2@XZ` | missing | |
| `?sbumpc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@QEAAHXZ` | missing | |
| `?sbumpc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@QEAAGXZ` | missing | |
| `?setbuf@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAAPEAV12@PEAD_J@Z` | missing | |
| `?setbuf@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAAPEAV12@PEA_W_J@Z` | missing | |
| `?setg@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAAXPEAD00@Z` | missing | |
| `?setg@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEAAXPEA_W00@Z` | missing | |
| `?setp@?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAAXPEAD0@Z` | missing | |
| `?setp@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEAAXPEA_W0@Z` | missing | |
| `?setprecision@std@@YA?AU?$_Smanip@_J@1@_J@Z` | missing | |
| `?setstate@?$basic_ios@DU?$char_traits@D@std@@@std@@QEAAXH_N@Z` | missing | |
| `?setstate@?$basic_ios@_WU?$char_traits@_W@std@@@std@@QEAAXH_N@Z` | missing | |
| `?setw@std@@YA?AU?$_Smanip@_J@1@_J@Z` | missing | |
| `?sgetc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@QEAAHXZ` | missing | |
| `?sgetc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@QEAAGXZ` | missing | |
| `?showmanyc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAA_JXZ` | missing | |
| `?showmanyc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAA_JXZ` | missing | |
| `?snextc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@QEAAHXZ` | missing | |
| `?snextc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@QEAAGXZ` | missing | |
| `?sputc@?$basic_streambuf@DU?$char_traits@D@std@@@std@@QEAAHD@Z` | missing | |
| `?sputc@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@QEAAG_W@Z` | missing | |
| `?sputn@?$basic_streambuf@DU?$char_traits@D@std@@@std@@QEAA_JPEBD_J@Z` | missing | |
| `?sputn@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@QEAA_JPEB_W_J@Z` | missing | |
| `?sync@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAAHXZ` | missing | |
| `?sync@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAAHXZ` | missing | |
| `?tolower@?$ctype@D@std@@QEBADD@Z` | missing | |
| `?tolower@?$ctype@D@std@@QEBAPEBDPEADPEBD@Z` | missing | |
| `?tolower@?$ctype@_W@std@@QEBAPEB_WPEA_WPEB_W@Z` | missing | |
| `?tolower@?$ctype@_W@std@@QEBA_W_W@Z` | missing | |
| `?uflow@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAAHXZ` | missing | |
| `?uflow@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAAGXZ` | missing | |
| `?uncaught_exception@std@@YA_NXZ` | missing | |
| `?widen@?$basic_ios@_WU?$char_traits@_W@std@@@std@@QEBA_WD@Z` | missing | |
| `?widen@?$ctype@_W@std@@QEBA_WD@Z` | missing | |
| `?width@ios_base@std@@QEAA_J_J@Z` | missing | |
| `?width@ios_base@std@@QEBA_JXZ` | missing | |
| `?xsgetn@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAA_JPEAD_J@Z` | missing | |
| `?xsgetn@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAA_JPEA_W_J@Z` | missing | |
| `?xsputn@?$basic_streambuf@DU?$char_traits@D@std@@@std@@MEAA_JPEBD_J@Z` | missing | |
| `?xsputn@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@MEAA_JPEB_W_J@Z` | missing | |
| `_FInf` | missing | |
| `_Getcoll` | missing | |
| `_Strcoll` | missing | |
| `_Strxfrm` | missing | |
| `_Wcscoll` | missing | |
| `_Wcsxfrm` | missing | |

### `msvcr110.dll`: 185 done, 11 accepted, 10 missing

| Function | State | Notes |
|---|---|---|
| `??0_SpinLock@details@Concurrency@@QEAA@AECJ@Z` | done | |
| `??0bad_cast@std@@QEAA@AEBV01@@Z` | done | |
| `??0bad_cast@std@@QEAA@PEBD@Z` | done | |
| `??0critical_section@Concurrency@@QEAA@XZ` | done | |
| `??0event@Concurrency@@QEAA@XZ` | done | |
| `??0exception@std@@QEAA@AEBQEBD@Z` | done | |
| `??0exception@std@@QEAA@AEBV01@@Z` | done | |
| `??0exception@std@@QEAA@XZ` | done | |
| `??0invalid_operation@Concurrency@@QEAA@PEBD@Z` | done | |
| `??0scoped_lock@critical_section@Concurrency@@QEAA@AEAV12@@Z` | done | |
| `??0task_canceled@Concurrency@@QEAA@XZ` | done | |
| `??1_SpinLock@details@Concurrency@@QEAA@XZ` | done | |
| `??1bad_cast@std@@UEAA@XZ` | done | |
| `??1critical_section@Concurrency@@QEAA@XZ` | done | |
| `??1event@Concurrency@@QEAA@XZ` | done | |
| `??1exception@std@@UEAA@XZ` | done | |
| `??1scoped_lock@critical_section@Concurrency@@QEAA@XZ` | done | |
| `??2@YAPEAX_K@Z` | done | without memory the program stops, instead of std::bad_alloc |
| `??3@YAXPEAX@Z` | done | |
| `??8type_info@@QEBA_NAEBV0@@Z` | done | |
| `??9type_info@@QEBA_NAEBV0@@Z` | done | |
| `?Alloc@Concurrency@@YAPEAX_K@Z` | done | |
| `?Free@Concurrency@@YAXPEAX@Z` | done | |
| `?_Cancel@_CancellationTokenState@details@Concurrency@@QEAAXXZ` | missing | task scheduler |
| `?_Cancel@_TaskCollection@details@Concurrency@@QEAAXXZ` | missing | task scheduler |
| `?_DeregisterCallback@_CancellationTokenState@details@Concurrency@@QEAAXPEAV_CancellationTokenRegistration@23@@Z` | missing | task scheduler |
| `?_GetCurrentInlineDepth@_StackGuard@details@Concurrency@@CAAEA_KXZ` | done | |
| `?_NewCollection@_AsyncTaskCollection@details@Concurrency@@SAPEAV123@PEAV_CancellationTokenState@23@@Z` | missing | task scheduler |
| `?_NewTokenState@_CancellationTokenState@details@Concurrency@@SAPEAV123@XZ` | missing | task scheduler |
| `?_Oversubscribe@_Context@details@Concurrency@@SAX_N@Z` | accepted | a hint for the scheduler |
| `?_RegisterCallback@_CancellationTokenState@details@Concurrency@@QEAAPEAV_CancellationTokenRegistration@23@P6AXPEAX@Z0H@Z` | missing | task scheduler |
| `?_ReportUnobservedException@details@Concurrency@@YAXXZ` | missing | task scheduler |
| `?_RunAndWait@_TaskCollection@details@Concurrency@@QEAA?AW4_TaskCollectionStatus@23@PEAV_UnrealizedChore@23@@Z` | missing | task scheduler |
| `?_Schedule@_TaskCollection@details@Concurrency@@QEAAXPEAV_UnrealizedChore@23@@Z` | missing | task scheduler |
| `?_ScheduleTask@_CurrentScheduler@details@Concurrency@@SAXP6AXPEAX@Z0@Z` | missing | task scheduler |
| `?__ExceptionPtrCopy@@YAXPEAXPEBX@Z` | done | |
| `?__ExceptionPtrCreate@@YAXPEAX@Z` | done | |
| `?__ExceptionPtrCurrentException@@YAXPEAX@Z` | done | through the host program (set_exception_hooks) |
| `?__ExceptionPtrDestroy@@YAXPEAX@Z` | done | |
| `?__ExceptionPtrRethrow@@YAXPEBX@Z` | done | through the host program (set_exception_hooks) |
| `?_name_internal_method@type_info@@QEBAPEBDPEAU__type_info_node@@@Z` | done | names with templates are not undecorated |
| `?_type_info_dtor_internal_method@type_info@@QEAAXXZ` | done | |
| `?before@type_info@@QEBA_NAEBV1@@Z` | done | |
| `?set@event@Concurrency@@QEAAXXZ` | done | |
| `?terminate@@YAXXZ` | done | |
| `?wait@Concurrency@@YAXI@Z` | done | |
| `?wait@event@Concurrency@@QEAA_KI@Z` | done | |
| `?what@exception@std@@UEBAPEBDXZ` | done | |
| `_CxxThrowException` | done | through the host program (set_exception_hooks) |
| `_XcptFilter` | accepted | "continue the search" |
| `__C_specific_handler` | accepted | never called: the host program's exceptions read its tables |
| `__CppXcptFilter` | accepted | "continue the search" |
| `__CxxFrameHandler3` | accepted | never called: the host program's exceptions read its tables |
| `__RTDynamicCast` | done | a failed cast to a reference stops the program: the title's std::bad_cast is not the library's to throw |
| `__RTtypeid` | done | |
| `__clean_type_info_names_internal` | accepted | the names belong to the layer |
| `__dllonexit` | done | |
| `__getmainargs` | done | |
| `__iob_func` | done | standard output and error go to NUE's log |
| `__set_app_type` | accepted | |
| `__setusermatherr` | accepted | mathematics never call it |
| `_acmdln` | done | SystemConfig::command_line |
| `_amsg_exit` | done | |
| `_atoi64` | done | |
| `_calloc_crt` | done | |
| `_cexit` | done | |
| `_commode` | accepted | |
| `_configthreadlocale` | accepted | the locale is always "C" |
| `_errno` | done | |
| `_exit` | done | |
| `_finite` | done | |
| `_finitef` | done | |
| `_fmode` | accepted | files opened without "t" or "b" are text |
| `_i64toa_s` | done | |
| `_initterm` | done | |
| `_initterm_e` | done | |
| `_isnan` | done | |
| `_isnanf` | done | |
| `_itoa` | done | |
| `_itoa_s` | done | |
| `_itow_s` | done | |
| `_localtime64_s` | done | |
| `_lock` | done | |
| `_makepath` | done | |
| `_makepath_s` | done | |
| `_malloc_crt` | done | |
| `_onexit` | done | |
| `_purecall` | done | |
| `_set_invalid_parameter_handler` | done | |
| `_set_purecall_handler` | done | |
| `_snprintf` | done | |
| `_snprintf_s` | done | |
| `_snwprintf` | done | |
| `_snwprintf_s` | done | |
| `_snwscanf_s` | done | |
| `_splitpath` | done | |
| `_splitpath_s` | done | |
| `_stricmp` | done | |
| `_strnicmp` | done | |
| `_strtoui64` | done | |
| `_time64` | done | |
| `_ui64toa_s` | done | |
| `_ultow_s` | done | |
| `_unlock` | done | |
| `_vsnprintf` | done | |
| `_vsnprintf_s` | done | |
| `_vswprintf_c_l` | done | the locale is not used: always "C" |
| `_wcsicmp` | done | |
| `_wcsnicmp` | done | |
| `_wcstoui64` | done | |
| `_wtoi` | done | |
| `_wtol` | done | |
| `acos` | done | the host's: the last bit may differ |
| `acosf` | done | the host's: the last bit may differ |
| `asinf` | done | the host's: the last bit may differ |
| `atan2` | done | the host's: the last bit may differ |
| `atan2f` | done | the host's: the last bit may differ |
| `atanf` | done | the host's: the last bit may differ |
| `atof` | done | |
| `atoi` | done | |
| `atol` | done | |
| `bsearch` | done | |
| `calloc` | done | |
| `cos` | done | the host's: the last bit may differ |
| `cosf` | done | the host's: the last bit may differ |
| `exit` | done | |
| `exp` | done | the host's: the last bit may differ |
| `expf` | done | the host's: the last bit may differ |
| `fclose` | done | |
| `fflush` | done | |
| `fgets` | done | |
| `fmod` | done | |
| `fmodf` | done | |
| `fopen` | done | no "ccs=": files are bytes |
| `fopen_s` | done | |
| `fprintf` | done | |
| `free` | done | |
| `fseek` | done | |
| `fwrite` | done | |
| `isalpha` | done | |
| `isspace` | done | |
| `isupper` | done | |
| `iswspace` | done | |
| `isxdigit` | done | |
| `ldexp` | done | |
| `ldiv` | done | |
| `log` | done | the host's: the last bit may differ |
| `log10` | done | the host's: the last bit may differ |
| `log10f` | done | the host's: the last bit may differ |
| `logf` | done | the host's: the last bit may differ |
| `malloc` | done | |
| `memchr` | done | |
| `memcmp` | done | |
| `memcpy` | done | |
| `memcpy_s` | done | |
| `memmove` | done | |
| `memset` | done | |
| `pow` | done | the host's: the last bit may differ |
| `powf` | done | the host's: the last bit may differ |
| `printf` | done | to NUE's log |
| `qsort` | done | |
| `rand` | done | |
| `realloc` | done | |
| `sin` | done | the host's: the last bit may differ |
| `sinf` | done | the host's: the last bit may differ |
| `sinh` | done | the host's: the last bit may differ |
| `sprintf` | done | |
| `sprintf_s` | done | |
| `sqrt` | done | |
| `srand` | done | |
| `sscanf` | done | |
| `sscanf_s` | done | |
| `strcat_s` | done | |
| `strchr` | done | |
| `strcmp` | done | |
| `strcpy_s` | done | |
| `strncmp` | done | |
| `strncpy` | done | |
| `strncpy_s` | done | |
| `strrchr` | done | |
| `strstr` | done | |
| `strtod` | done | |
| `strtol` | done | |
| `strtoul` | done | |
| `swprintf_s` | done | |
| `swscanf` | done | |
| `swscanf_s` | done | |
| `tan` | done | the host's: the last bit may differ |
| `tanf` | done | the host's: the last bit may differ |
| `tanhf` | done | the host's: the last bit may differ |
| `tolower` | done | |
| `toupper` | done | |
| `towlower` | done | |
| `towupper` | done | |
| `vsprintf_s` | done | |
| `vswprintf_s` | done | |
| `wcscat_s` | done | |
| `wcschr` | done | |
| `wcscpy_s` | done | |
| `wcslen` | done | |
| `wcsncmp` | done | |
| `wcsncpy_s` | done | |
| `wcsstr` | done | |
| `wcstol` | done | |
| `wcstombs_s` | done | |
| `wcstoul` | done | |

### `vccorlib110.dll`: 0 done, 0 accepted, 68 missing

| Function | State | Notes |
|---|---|---|
| `??0COMException@Platform@@QE$AAA@H@Z` | missing | |
| `??0ChangedStateException@Platform@@QE$AAA@XZ` | missing | |
| `??0Delegate@Platform@@QE$AAA@XZ` | missing | |
| `??0DisconnectedException@Platform@@QE$AAA@XZ` | missing | |
| `??0FailureException@Platform@@QE$AAA@XZ` | missing | |
| `??0InvalidArgumentException@Platform@@QE$AAA@XZ` | missing | |
| `??0NotImplementedException@Platform@@QE$AAA@XZ` | missing | |
| `??0NullReferenceException@Platform@@QE$AAA@XZ` | missing | |
| `??0Object@Platform@@QE$AAA@XZ` | missing | |
| `??0OutOfBoundsException@Platform@@QE$AAA@XZ` | missing | |
| `??0OutOfMemoryException@Platform@@QE$AAA@XZ` | missing | |
| `?Allocate@Heap@Details@Platform@@SAPEAX_K@Z` | missing | |
| `?AllocateException@Heap@Details@Platform@@SAPEAX_K@Z` | missing | |
| `?CreateException@Exception@Platform@@SAPE$AAV12@H@Z` | missing | |
| `?CreateValue@Details@Platform@@YAPE$AAVObject@2@PE$AAVType@2@PEBX@Z` | missing | |
| `?Equals@Object@Platform@@QE$AAA_NPE$AAV12@@Z` | missing | |
| `?EventSourceAdd@Details@Platform@@YA?AVEventRegistrationToken@Foundation@Windows@@PEAPEAXPEAUEventLock@12@PE$AAVDelegate@2@@Z` | missing | |
| `?EventSourceGetTargetArray@Details@Platform@@YAPEAXPEAXPEAUEventLock@12@@Z` | missing | |
| `?EventSourceGetTargetArrayEvent@Details@Platform@@YAPEAXPEAXI@Z` | missing | |
| `?EventSourceGetTargetArraySize@Details@Platform@@YAIPEAX@Z` | missing | |
| `?EventSourceInitialize@Details@Platform@@YAXPEAPEAX@Z` | missing | |
| `?EventSourceRemove@Details@Platform@@YAXPEAPEAXPEAUEventLock@12@VEventRegistrationToken@Foundation@Windows@@@Z` | missing | |
| `?EventSourceUninitialize@Details@Platform@@YAXPEAPEAX@Z` | missing | |
| `?Free@Heap@Details@Platform@@SAXPEAX@Z` | missing | |
| `?FreeException@Heap@Details@Platform@@SAXPEAX@Z` | missing | |
| `?GetActivationFactory@Details@Platform@@YAJPEAVModuleBase@1WRL@Microsoft@@PEAUHSTRING__@@PEAPEAUIActivationFactory@@@Z` | missing | |
| `?GetActivationFactoryByPCWSTR@@YAJPEAXAEAVGuid@Platform@@PEAPEAX@Z` | missing | |
| `?GetCmdArguments@Details@Platform@@YAPEAPEA_WPEAH@Z` | missing | |
| `?GetIBoxArrayVtable@Details@Platform@@YAPEAXPEAX@Z` | missing | |
| `?GetIBoxVtable@Details@Platform@@YAPEAXPEAX@Z` | missing | |
| `?GetIidsFn@@YAJHPEAKPEBU__s_GUID@@PEAPEAVGuid@Platform@@@Z` | missing | |
| `?GetObjectContext@Details@Platform@@YAPEAUIUnknown@@XZ` | missing | |
| `?GetProxyImpl@Details@Platform@@YAJPEAUIUnknown@@AEBU_GUID@@0PEAPEAU3@@Z` | missing | |
| `?GetWeakReference@Details@Platform@@YAPEAU__abi_IUnknown@@QE$ADVObject@2@@Z` | missing | |
| `?InitializeData@Details@Platform@@YAJH@Z` | missing | |
| `?ReCreateException@Exception@Platform@@SAPE$AAV12@H@Z` | missing | |
| `?ReCreateFromException@Details@Platform@@YAJPE$AAVException@2@@Z` | missing | |
| `?ReleaseInContextImpl@Details@Platform@@YAJPEAUIUnknown@@0@Z` | missing | |
| `?ResolveWeakReference@Details@Platform@@YAPE$AAVObject@2@AEBU_GUID@@PEAPEAU__abi_IUnknown@@@Z` | missing | |
| `?TerminateModule@Details@Platform@@YA_NPEAVModuleBase@1WRL@Microsoft@@@Z` | missing | |
| `?ToString@Boolean@Platform@@QEAAPE$AAVString@2@XZ` | missing | |
| `?ToString@Enum@Platform@@QE$AAAPE$AAVString@2@XZ` | missing | |
| `?ToString@Guid@Platform@@QEAAPE$AAVString@2@XZ` | missing | |
| `?ToString@int32@default@@QEAAPE$AAVString@Platform@@XZ` | missing | |
| `?ToString@uint16@default@@QEAAPE$AAVString@Platform@@XZ` | missing | |
| `?ToString@uint32@default@@QEAAPE$AAVString@Platform@@XZ` | missing | |
| `?ToString@uint64@default@@QEAAPE$AAVString@Platform@@XZ` | missing | |
| `?UninitializeData@Details@Platform@@YAXH@Z` | missing | |
| `?__abi_FailFast@@YAXXZ` | missing | |
| `?__abi_ObjectToString@__abi_details@@YAPE$AAVString@Platform@@PE$AAVObject@3@_N@Z` | missing | |
| `?__abi_WinRTraiseAccessDeniedException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseCOMException@@YAXJ@Z` | missing | |
| `?__abi_WinRTraiseChangedStateException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseClassNotRegisteredException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseDisconnectedException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseFailureException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseInvalidArgumentException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseInvalidCastException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseNotImplementedException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseNullReferenceException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseObjectDisposedException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseOperationCanceledException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseOutOfBoundsException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseOutOfMemoryException@@YAXXZ` | missing | |
| `?__abi_WinRTraiseWrongThreadException@@YAXXZ` | missing | |
| `?__abi_make_type_id@@YAPE$AAVType@Platform@@AEBU__abi_type_descriptor@@@Z` | missing | |
| `?get@FullName@Type@Platform@@QE$AAAPE$AAVString@3@XZ` | missing | |
| `?get@Message@Exception@Platform@@QE$AAAPE$AAVString@3@XZ` | missing | |

### `ws2_32.dll`: 0 done, 0 accepted, 45 missing

| Function | State | Notes |
|---|---|---|
| `#1` | missing | |
| `#10` | missing | |
| `#11` | missing | |
| `#111` | missing | |
| `#112` | missing | |
| `#115` | missing | |
| `#116` | missing | |
| `#12` | missing | |
| `#13` | missing | |
| `#14` | missing | |
| `#15` | missing | |
| `#151` | missing | |
| `#16` | missing | |
| `#17` | missing | |
| `#18` | missing | |
| `#19` | missing | |
| `#2` | missing | |
| `#20` | missing | |
| `#21` | missing | |
| `#22` | missing | |
| `#23` | missing | |
| `#3` | missing | |
| `#4` | missing | |
| `#5` | missing | |
| `#51` | missing | |
| `#52` | missing | |
| `#6` | missing | |
| `#7` | missing | |
| `#8` | missing | |
| `#9` | missing | |
| `WSACloseEvent` | missing | |
| `WSACreateEvent` | missing | |
| `WSAEventSelect` | missing | |
| `WSAGetOverlappedResult` | missing | |
| `WSARecv` | missing | |
| `WSARecvFrom` | missing | |
| `WSAResetEvent` | missing | |
| `WSASend` | missing | |
| `WSASendTo` | missing | |
| `WSASetEvent` | missing | |
| `WSASocketW` | missing | |
| `WSAWaitForMultipleEvents` | missing | |
| `freeaddrinfo` | missing | |
| `getaddrinfo` | missing | |
| `getnameinfo` | missing | |

### `xg_x.dll`: 0 done, 0 accepted, 7 missing

| Function | State | Notes |
|---|---|---|
| `XGComputeOptimalDepthStencilTileModes` | missing | |
| `XGComputeOptimalTileMode` | missing | |
| `XGComputeTexture2DLayout` | missing | |
| `XGComputeTexture3DLayout` | missing | |
| `XGCreateTexture1DComputer` | missing | |
| `XGCreateTexture2DComputer` | missing | |
| `XGCreateTexture3DComputer` | missing | |
