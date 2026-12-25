// The functions of kernelx.dll as the guest calls them: Windows' names, argument order and results, with fixed-size types. The tests call them directly.
#pragma once
#include "kernel/kernel.hpp"

namespace nue::legacy::xone::kernel {

using Bool = int32_t;
struct SystemTime { uint16_t year, month, day_of_week, day, hour, minute, second, milliseconds; };
struct FileTime { uint32_t low, high; };

// ---- threads.cpp, fibers.cpp
Handle CreateThread(void* security, uint64_t stack, uint64_t start, uint64_t parameter, uint32_t flags, uint32_t* id);
void ExitThread(uint32_t code);
Handle OpenThread(uint32_t access, Bool inherit, uint32_t id);
uint32_t GetCurrentThreadId();
Handle GetCurrentThread();
Handle GetCurrentProcess();
uint32_t GetCurrentProcessId();
uint32_t GetThreadId(Handle thread);
Bool GetExitCodeThread(Handle thread, uint32_t* code);
uint32_t ResumeThread(Handle thread);
uint32_t SuspendThread(Handle thread);
Bool SetThreadPriority(Handle thread, int32_t priority);
int32_t GetThreadPriority(Handle thread);
uint64_t SetThreadAffinityMask(Handle thread, uint64_t mask);
Bool SetThreadIdealProcessorEx(Handle thread, const void* ideal, void* previous);
Bool GetProcessAffinityMask(Handle process, uint64_t* mask, uint64_t* system);
Bool SetProcessAffinityMask(Handle process, uint64_t mask);
Bool GetThreadTimes(Handle thread, uint64_t* created, uint64_t* ended, uint64_t* kernel, uint64_t* user);
Bool SwitchToThread();
uint32_t SleepEx(uint32_t milliseconds, Bool alertable);
void Sleep(uint32_t milliseconds);
uint32_t TlsAlloc();
Bool TlsFree(uint32_t index);
uint64_t TlsGetValue(uint32_t index);
Bool TlsSetValue(uint32_t index, uint64_t value);
uint64_t ConvertThreadToFiber(uint64_t parameter);
Bool ConvertFiberToThread();
uint64_t CreateFiberEx(uint64_t commit, uint64_t reserve, uint32_t flags, uint64_t start, uint64_t parameter);
uint64_t CreateFiber(uint64_t stack, uint64_t start, uint64_t parameter);
void DeleteFiber(Fiber* fiber);
void SwitchToFiber(Fiber* fiber);

// ---- sync.cpp
Handle CreateEventExW(void* security, const char16_t* name, uint32_t flags, uint32_t access);
Handle CreateEventW(void* security, Bool manual, Bool set, const char16_t* name);
Handle CreateEventA(void* security, Bool manual, Bool set, const char* name);
Bool SetEvent(Handle event);
Bool ResetEvent(Handle event);
Handle CreateMutexExW(void* security, const char16_t* name, uint32_t flags, uint32_t access);
Handle CreateMutexW(void* security, Bool owned, const char16_t* name);
Handle CreateMutexA(void* security, Bool owned, const char* name);
Bool ReleaseMutex(Handle mutex);
Handle CreateSemaphoreExW(void* security, int32_t initial, int32_t maximum, const char16_t* name, uint32_t flags, uint32_t access);
Bool ReleaseSemaphore(Handle semaphore, int32_t count, int32_t* previous);
uint32_t WaitForSingleObjectEx(Handle object, uint32_t milliseconds, Bool alertable);
uint32_t WaitForSingleObject(Handle object, uint32_t milliseconds);
uint32_t WaitForMultipleObjectsEx(uint32_t count, const Handle* objects, Bool all, uint32_t milliseconds, Bool alertable);
uint32_t WaitForMultipleObjects(uint32_t count, const Handle* objects, Bool all, uint32_t milliseconds);
Bool CloseHandle(Handle handle);

struct CriticalSection { uint64_t debug; std::atomic<int32_t> lock; int32_t recursion; uint64_t owner; uint64_t semaphore, spin; };
static_assert(sizeof(CriticalSection) == 40);
void InitializeCriticalSection(CriticalSection* section);
Bool InitializeCriticalSectionAndSpinCount(CriticalSection* section, uint32_t spin);
Bool InitializeCriticalSectionEx(CriticalSection* section, uint32_t spin, uint32_t flags);
void DeleteCriticalSection(CriticalSection* section);
void EnterCriticalSection(CriticalSection* section);
Bool TryEnterCriticalSection(CriticalSection* section);
void LeaveCriticalSection(CriticalSection* section);

struct SrwLock { std::atomic<int32_t> state; int32_t unused; };
void InitializeSRWLock(SrwLock* lock);
void AcquireSRWLockExclusive(SrwLock* lock);
Bool TryAcquireSRWLockExclusive(SrwLock* lock);
void ReleaseSRWLockExclusive(SrwLock* lock);
void AcquireSRWLockShared(SrwLock* lock);
Bool TryAcquireSRWLockShared(SrwLock* lock);
void ReleaseSRWLockShared(SrwLock* lock);
struct ConditionVariable { std::atomic<int32_t> sequence; int32_t unused; };
void InitializeConditionVariable(ConditionVariable* variable);
Bool SleepConditionVariableCS(ConditionVariable* variable, CriticalSection* section, uint32_t milliseconds);
Bool SleepConditionVariableSRW(ConditionVariable* variable, SrwLock* lock, uint32_t milliseconds, uint32_t flags);
void WakeConditionVariable(ConditionVariable* variable);
void WakeAllConditionVariable(ConditionVariable* variable);

// ---- completion.cpp
Handle CreateIoCompletionPort(Handle file, Handle port, uint64_t key, uint32_t threads);
Bool GetQueuedCompletionStatus(Handle port, uint32_t* bytes, uint64_t* key, void** overlapped, uint32_t milliseconds);
Bool PostQueuedCompletionStatus(Handle port, uint32_t bytes, uint64_t key, void* overlapped);

// ---- memory.cpp
void simulate_host_page(uint64_t bytes);     // for the tests: as if the host had larger pages (a multiple of its own); 0: its own
uint64_t VirtualAlloc(uint64_t address, uint64_t size, uint32_t type, uint32_t protection);
Bool VirtualFree(uint64_t address, uint64_t size, uint32_t type);
Bool VirtualProtect(uint64_t address, uint64_t size, uint32_t protection, uint32_t* previous);
struct MemoryBasicInformation { uint64_t base, allocation_base; uint32_t allocation_protect, pad; uint64_t size; uint32_t state, protect, type, pad2; };
uint64_t VirtualQuery(uint64_t address, MemoryBasicInformation* out, uint64_t bytes);
Handle GetProcessHeap();
void* HeapAlloc(Handle heap, uint32_t flags, uint64_t bytes);
void* HeapReAlloc(Handle heap, uint32_t flags, void* block, uint64_t bytes);
Bool HeapFree(Handle heap, uint32_t flags, void* block);
uint64_t HeapSize(Handle heap, uint32_t flags, const void* block);
void* XMemAlloc(X64Context& c, uint64_t bytes, uint64_t attributes);
void XMemFree(X64Context& c, void* block, uint64_t attributes);
void* XMemAllocDefault(uint64_t bytes, uint64_t attributes);
void XMemFreeDefault(void* block, uint64_t attributes);
void XMemSetAllocationHooks(uint64_t allocate, uint64_t release);
Bool TitleMemoryStatus(void* status);

// ---- files.cpp
Handle CreateFileW(const char16_t* path, uint32_t access, uint32_t share, void* security, uint32_t disposition, uint32_t flags, Handle like);
Handle CreateFileA(const char* path, uint32_t access, uint32_t share, void* security, uint32_t disposition, uint32_t flags, Handle like);
Handle CreateFile2(const char16_t* path, uint32_t access, uint32_t share, uint32_t disposition, const void* extended);
Bool ReadFile(Handle file, void* buffer, uint32_t bytes, uint32_t* read, Overlapped* overlapped);
Bool WriteFile(Handle file, const void* buffer, uint32_t bytes, uint32_t* written, Overlapped* overlapped);
Bool GetOverlappedResultEx(Handle file, Overlapped* overlapped, uint32_t* bytes, uint32_t milliseconds, Bool alertable);
Bool GetOverlappedResult(Handle file, Overlapped* overlapped, uint32_t* bytes, Bool wait);
Bool FlushFileBuffers(Handle file);
Bool SetEndOfFile(Handle file);
Bool GetFileSizeEx(Handle file, int64_t* size);
Bool SetFilePointerEx(Handle file, int64_t distance, int64_t* position, uint32_t method);
uint32_t SetFilePointer(Handle file, int32_t distance, int32_t* high, uint32_t method);
Bool GetFileInformationByHandleEx(Handle file, int32_t what, void* out, uint32_t bytes);
Bool GetFileAttributesExW(const char16_t* path, int32_t level, void* out);
Bool GetFileAttributesExA(const char* path, int32_t level, void* out);
Bool DeleteFileW(const char16_t* path);
Bool DeleteFileA(const char* path);
Bool CreateDirectoryW(const char16_t* path, void* security);
Bool CreateDirectoryA(const char* path, void* security);
Bool RemoveDirectoryW(const char16_t* path);
Bool RemoveDirectoryA(const char* path);
Bool MoveFileExW(const char16_t* from, const char16_t* to, uint32_t flags);
int32_t CopyFile2(X64Context& c, const char16_t* from, const char16_t* to, const void* parameters);
Bool GetDiskFreeSpaceExW(const char16_t* path, uint64_t* available, uint64_t* total, uint64_t* free);
Handle FindFirstFileExW(const char16_t* path, int32_t level, void* out, int32_t search, void* filter, uint32_t flags);
Handle FindFirstFileExA(const char* path, int32_t level, void* out, int32_t search, void* filter, uint32_t flags);
Bool FindNextFileW(Handle find, void* out);
Bool FindNextFileA(Handle find, void* out);
Bool FindClose(Handle find);

// ---- time.cpp
Bool QueryPerformanceCounter(int64_t* out);
Bool QueryPerformanceFrequency(int64_t* out);
uint32_t GetTickCount();
uint64_t GetTickCount64();
void GetSystemTime(SystemTime* out);
void GetSystemTimeAsFileTime(FileTime* out);
Bool SystemTimeToFileTime(const SystemTime* in, FileTime* out);
Bool FileTimeToSystemTime(const FileTime* in, SystemTime* out);
Bool FileTimeToLocalFileTime(const FileTime* in, FileTime* out);
int32_t CompareFileTime(const FileTime* a, const FileTime* b);

// ---- text.cpp
int32_t MultiByteToWideChar(uint32_t page, uint32_t flags, const char* in, int32_t in_bytes, char16_t* out, int32_t capacity);
int32_t WideCharToMultiByte(uint32_t page, uint32_t flags, const char16_t* in, int32_t in_length, char* out, int32_t capacity, const char* missing, Bool* used);
int32_t GetUserDefaultLocaleName(char16_t* out, int32_t capacity);
uint32_t LocaleNameToLCID(const char16_t* name, uint32_t flags);

// ---- process.cpp
uint32_t GetLastError();
void SetLastError(uint32_t error);
uint64_t EncodePointer(uint64_t pointer);
uint64_t DecodePointer(uint64_t pointer);
void OutputDebugStringA(const char* text);
void OutputDebugStringW(const char16_t* text);
void DebugBreak(X64Context& c);
void RaiseException(X64Context& c, uint32_t code, uint32_t flags, uint32_t count, const uint64_t* arguments);
uint64_t LoadLibraryExW(const char16_t* name, Handle file, uint32_t flags);
uint64_t LoadLibraryW(const char16_t* name);
Bool FreeLibrary(uint64_t module);
uint64_t GetProcAddress(uint64_t module, const char* name);
uint64_t GetModuleHandleW(const char16_t* name);
Bool DisableThreadLibraryCalls(uint64_t module);
void ExitProcess(uint32_t code);

}  // namespace nue::legacy::xone::kernel
