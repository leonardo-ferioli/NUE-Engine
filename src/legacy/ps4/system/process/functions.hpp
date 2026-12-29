// The functions a title calls, by the files that have them; exports.cpp puts them into the tables. They have the console's names where C++ allows it: what is called exit, abort or
// __error there has a plainer name here.
#pragma once
#include "process/types.hpp"

#include "nue_legacy/ps4/bridge/abi.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::process {

inline constexpr int32_t kProcessId = 100;
inline constexpr int32_t kMaxDescriptorsOfProcess = 1024;                   // the size of the table of files/

// ---- model.cpp
uint64_t sceKernelGetProcParam();
int32_t sceKernelGetCompiledSdkVersion(uint32_t* out);
int32_t sceKernelGetSystemSwVersion(SoftwareVersion* out);
int32_t sceKernelGetAllowedSdkVersionOnSystem(uint32_t* out);
int32_t sceKernelIsNeoMode();
int32_t sceKernelHasNeoMode();
int32_t sceKernelIsAuthenticNeo();
int32_t sceKernelSwitchToNeoMode();
int32_t sceKernelIsCEX();
uint32_t sceKernelGetMainSocId();
uint64_t sceKernelGetCpuFrequency();
int32_t sceKernelGetCpumode();
int32_t sceKernelGetCurrentCpu();

// ---- identity.cpp
int32_t getpid();
int32_t getppid();
int32_t getuid();
int32_t geteuid();
int32_t getgid();
int32_t getegid();
int32_t issetugid();
int32_t sceKernelGetProcessName(int32_t process, char* out);
int32_t sceKernelGetAppInfo(int32_t process, AppInfo* out);
int32_t sceKernelGetProcessType(int32_t process);
int32_t get_process_type_info(ProcessTypeInfo* out);
int32_t sceKernelTitleWorkaroundIsEnabled(const TitleWorkaround* workaround, uint32_t bit, int32_t* out);
int32_t sceKernelIsInSandbox();
const char* sceKernelGetFsSandboxRandomWord();
int32_t sceKernelSetProcessProperty();
int32_t get_authinfo(int32_t process, uint64_t* out);
int32_t registry_call(int32_t operation, int32_t key, int32_t* result, void* value, uint64_t bytes);

// ---- modules.cpp
int32_t sceKernelLoadStartModule(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, uint32_t flags, const void* option, int32_t* answer);
int32_t sceKernelLoadStartModuleForSysmodule(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, uint32_t flags, const void* option, int32_t* answer);
int32_t sceKernelStopUnloadModule(X64Context& c, int32_t handle, uint64_t arguments, uint64_t pointer, uint32_t flags, const void* option, int32_t* answer);
int32_t sceKernelDlsym(int32_t handle, const char* name, uint64_t* out);
int32_t sceKernelGetModuleList(int32_t* handles, uint64_t capacity, uint64_t* count);
int32_t sceKernelGetModuleList2(int32_t* handles, uint64_t capacity, uint64_t* count);
int32_t sceKernelGetModuleListInternal(int32_t* handles, uint64_t capacity, uint64_t* count);
int32_t sceKernelGetExecutableModuleHandle();

// ---- module_info.cpp
int32_t sceKernelGetModuleInfo(int32_t handle, ModuleInfo* out);
int32_t sceKernelGetModuleInfo2(int32_t handle, ModuleInfo* out);
int32_t sceKernelGetModuleInfoInternal(int32_t handle, ModuleInfoEx* out);
int32_t sceKernelGetModuleInfoFromAddr(uint64_t address, uint32_t where, ModuleInfoEx* out);
int32_t sceKernelGetModuleInfoForUnwind(uint64_t address, uint32_t where, ModuleInfoForUnwind* out);
int32_t internal_module_segment(uint64_t reserved, uint64_t address, SegmentInfo* out);
int32_t dynlib_get_obj_member(int32_t handle, uint32_t field, uint64_t* out);

// ---- sysmodule.cpp (libSceSysmodule)
int32_t sceSysmoduleLoadModule(X64Context& c, uint32_t id);
int32_t sceSysmoduleUnloadModule(X64Context& c, uint32_t id);
int32_t sceSysmoduleIsLoaded(uint32_t id);
int32_t sceSysmoduleLoadModuleInternal(X64Context& c, uint32_t id);
int32_t sceSysmoduleUnloadModuleInternal(X64Context& c, uint32_t id);
int32_t sceSysmoduleIsLoadedInternal(uint32_t id);
int32_t sceSysmoduleLoadModuleInternalWithArg(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, uint32_t flags, int32_t* answer);
int32_t sceSysmoduleUnloadModuleInternalWithArg(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, uint32_t flags, int32_t* answer);
int32_t sceSysmoduleGetModuleHandleInternal(uint32_t id, int32_t* out);
int32_t sceSysmoduleGetModuleInfoForUnwind(uint64_t address, uint32_t where, ModuleInfoForUnwind* out);
int32_t sceSysmoduleIsCalledFromSysModule();
int32_t sceSysmoduleIsCameraPreloaded();
int32_t sceSysmoduleMapLibcForLibkernel();
int32_t sceSysmodulePreloadModuleForLibkernel();

// ---- errno.cpp
int32_t* own_error();                                                       // __error
int32_t sceKernelError(int32_t error);

// ---- runtime.cpp
extern uint64_t g_stack_guard;                                              // __stack_chk_guard
extern uint32_t g_need_libc_internal;                                       // Need_sceLibcInternal: only its address counts, which makes a linker bring the library
extern char** g_environment;                                                // environ
extern const char* g_program_name;                                          // __progname
void choose_stack_guard();
void* tls_get_address(X64Context& c, const TlsIndex* index);                // __tls_get_addr
void rtld_set_heap_api(const uint64_t* functions);                          // _sceKernelRtldSetApplicationHeapAPI
void pthread_cxa_finalize(uint64_t module);                                 // __pthread_cxa_finalize
int32_t answer_no();                                                        // for questions whose answer is no on a console like this one
int32_t elf_match_address(const ModuleInfoEx* module, uint64_t address);    // __elf_phdr_match_addr

// ---- exit.cpp
void title_exit(X64Context& c, int32_t code);                               // exit
void title_exit_now(int32_t code);                                          // _exit
void title_abort(X64Context& c);                                            // abort
int32_t title_atexit(uint64_t function);                                    // atexit
int32_t cxa_atexit(uint64_t function, uint64_t argument, uint64_t owner);   // __cxa_atexit
void cxa_finalize(X64Context& c, uint64_t owner);                           // __cxa_finalize

// ---- debug.cpp
int32_t sceKernelDebugOutText(int32_t channel, const char* text);
int32_t sceKernelPrintf(const char* text, VarArgs arguments);
int32_t sceKernelDebugRaiseException(X64Context& c, uint32_t error, uint64_t reserved);
int32_t sceKernelDebugRaiseExceptionOnReleaseMode(X64Context& c, uint32_t error, uint64_t reserved);
void sceKernelPrintBacktraceWithModuleInfo(X64Context& c);
void sceKernelInternalHeapPrintBacktraceWithModuleInfo(X64Context& c);
void stack_check_failed(X64Context& c);                                     // __stack_chk_fail

// ---- random.cpp
uint32_t arc4random();
void arc4random_buf(void* to, uint64_t bytes);
uint32_t arc4random_uniform(uint32_t limit);
void arc4random_stir();
void arc4random_addrandom(uint8_t* bytes, int32_t count);
int32_t sceKernelUuidCreate(Uuid* out);
int32_t sceRandomGetRandomNumber(void* to, uint64_t bytes);                 // libSceRandom

// ---- sysctl.cpp
int32_t sysctl(const int32_t* name, uint32_t count, void* old, uint64_t* old_bytes, const void* fresh, uint64_t fresh_bytes);
int32_t sysctlbyname(const char* name, void* old, uint64_t* old_bytes, const void* fresh, uint64_t fresh_bytes);
int32_t sysctlnametomib(const char* name, int32_t* out, uint64_t* count);

// ---- resources.cpp
int32_t getdtablesize();
int64_t sysconf(int32_t what);
int32_t getrlimit(int32_t which, ResourceLimit* out);
int32_t setrlimit(int32_t which, const ResourceLimit* limit);
int32_t getrusage(int32_t who, int64_t* out);

// ---- plain_answers.cpp (libSceCoredump, libSceOpenPsId)
int32_t sceCoredumpRegisterCoredumpHandler(uint64_t handler, uint64_t stack_bytes, uint64_t argument);
int32_t sceCoredumpUnregisterCoredumpHandler();
int32_t only_in_the_handler();                                              // what the others of libSceCoredump say outside of it
int32_t sceKernelGetOpenPsId(uint8_t* out);

// ---- system_calls.cpp
int64_t title_syscall(X64Context& c, uint64_t number, uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g);          // syscall

}  // namespace nue::legacy::ps4::system::process
