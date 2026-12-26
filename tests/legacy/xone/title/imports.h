// What the test programs import. They have no C runtime: linked with kernel32.dll they run on Windows, with kernelx.dll in the layer, and both must write the
// same report.
#pragma once
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64; typedef int s32; typedef long long s64;
typedef void* HANDLE;
#define IMPORT __declspec(dllimport)
IMPORT HANDLE CreateThread(void*, u64, u32 (*)(void*), void*, u32, u32*);
IMPORT u32 WaitForSingleObject(HANDLE, u32);
IMPORT u32 WaitForMultipleObjects(u32, const HANDLE*, s32, u32);
IMPORT s32 CloseHandle(HANDLE);
IMPORT HANDLE CreateEventW(void*, s32, s32, const u16*);
IMPORT s32 SetEvent(HANDLE);
IMPORT s32 GetExitCodeThread(HANDLE, u32*);
IMPORT void ExitThread(u32);
IMPORT HANDLE CreateFileA(const char*, u32, u32, void*, u32, u32, HANDLE);
IMPORT s32 WriteFile(HANDLE, const void*, u32, u32*, void*);
IMPORT s32 ReadFile(HANDLE, void*, u32, u32*, void*);
IMPORT u32 GetLastError(void);
IMPORT void* VirtualAlloc(void*, u64, u32, u32);
IMPORT s32 VirtualFree(void*, u64, u32);
IMPORT void* ConvertThreadToFiber(void*);
IMPORT void* CreateFiber(u64, void (*)(void*), void*);
IMPORT void SwitchToFiber(void*);
IMPORT void DeleteFiber(void*);
IMPORT void InitializeCriticalSectionEx(void*, u32, u32);
IMPORT void EnterCriticalSection(void*);
IMPORT void LeaveCriticalSection(void*);
IMPORT void* GetModuleHandleW(const u16*);
IMPORT void* GetProcAddress(void*, const char*);
IMPORT s32 MultiByteToWideChar(u32, u32, const char*, s32, u16*, s32);
