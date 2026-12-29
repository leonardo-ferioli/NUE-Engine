// system/process: what a C library asks of libkernel before main and while the title runs. README.md has the list by subject, and what is different from the console.
#include "module.hpp"
#include "process/errno.hpp"
#include "process/functions.hpp"
#include "process/system_calls.hpp"

#include <cstddef>

namespace nue::legacy::ps4::system {
namespace {

using namespace process;

#define NAMED(name, function) NUE_PS4_EXPORT_AS(name, function, Done, "")
#define NO(name, note) NUE_PS4_EXPORT_AS(name, answer_no, Done, note)

constexpr const char kNoHeap[] = "the layer's memory does not come out of the title's heap";
constexpr const char kRetail[] = "no: a console as the shops sold it";
constexpr const char kNoSanitizer[] = "no";
constexpr const char kNoReport[] = "there is no crash report to add to";

const Export kKernel[] = {
    // the model, the versions
    NUE_PS4_EXPORT(sceKernelGetProcParam), NUE_PS4_EXPORT(sceKernelGetCompiledSdkVersion),
    NUE_PS4_EXPORT_NOTE(sceKernelGetSystemSwVersion, "9.00, or the title's own version if that is newer"), NUE_PS4_EXPORT(sceKernelGetAllowedSdkVersionOnSystem),
    NUE_PS4_EXPORT(sceKernelIsNeoMode), NUE_PS4_EXPORT(sceKernelHasNeoMode), NUE_PS4_EXPORT(sceKernelIsAuthenticNeo), NUE_PS4_EXPORT(sceKernelSwitchToNeoMode),
    NUE_PS4_EXPORT(sceKernelIsCEX), NUE_PS4_EXPORT_AS("sceKernelIsGenuineCEX", sceKernelIsCEX, Done, ""), NO("sceKernelIsProspero", kRetail), NO("sceKernelIsDevKit", kRetail),
    NO("sceKernelIsTestKit", kRetail), NO("sceKernelIsKratos", kRetail), NO("sceKernelIsAssistMode", kRetail), NO("sceKernelIsDevelopmentMode", kRetail),
    NO("sceKernelIsGenuineDevKit", kRetail), NO("sceKernelIsGenuineTestKit", kRetail), NO("sceKernelIsGenuineKratosCex", kRetail), NO("sceKernelIsGenuineN", kRetail),
    NO("sceKernelIsExperimentalBeta", kRetail), NO("sceKernelIsDebuggerAttached", kRetail), NO("sceKernelGetGPI", "no switches of a development board"),
    NUE_PS4_EXPORT_AS("sceKernelSetGPO", answer_no, Accepted, "no lamps of a development board"),
    NUE_PS4_EXPORT(sceKernelGetMainSocId), NUE_PS4_EXPORT(sceKernelGetCpuFrequency), NUE_PS4_EXPORT_NOTE(sceKernelGetCpumode, "from param.sfo"),
    NUE_PS4_EXPORT_NOTE(sceKernelGetCurrentCpu, "one that the thread may use, always the same: not where the host runs it"),
    // the process
    NUE_PS4_EXPORT(getpid), NUE_PS4_EXPORT(getppid), NUE_PS4_EXPORT(getuid), NUE_PS4_EXPORT(geteuid), NUE_PS4_EXPORT(getgid), NUE_PS4_EXPORT(getegid), NUE_PS4_EXPORT(issetugid),
    NUE_PS4_EXPORT(sceKernelGetProcessName), NUE_PS4_EXPORT(sceKernelGetAppInfo), NUE_PS4_EXPORT(sceKernelGetProcessType), NAMED("__sys_get_proc_type_info", get_process_type_info),
    NUE_PS4_EXPORT_NOTE(sceKernelTitleWorkaroundIsEnabled, "what the title asks about, not what a console would have for it"),
    NUE_PS4_EXPORT_AS("sceKernelTitleWorkdaroundIsEnabled", sceKernelTitleWorkaroundIsEnabled, Done, "the console has the name with this mistake too"),
    NUE_PS4_EXPORT(sceKernelIsInSandbox), NUE_PS4_EXPORT(sceKernelGetFsSandboxRandomWord), NUE_PS4_ACCEPTED(sceKernelSetProcessProperty, "nothing reads it"), NUE_PS4_EXPORT(get_authinfo),
    NUE_PS4_EXPORT_AS("__sys_regmgr_call", registry_call, Accepted, "ENOENT: the console's registry is not here"),
    // modules
    NUE_PS4_EXPORT_NOTE(sceKernelLoadStartModule, "modules that the host program has loaded beforehand, and the system's"), NUE_PS4_EXPORT(sceKernelLoadStartModuleForSysmodule),
    NUE_PS4_EXPORT(sceKernelStopUnloadModule), NUE_PS4_EXPORT(sceKernelDlsym), NUE_PS4_EXPORT(sceKernelGetModuleList), NUE_PS4_EXPORT(sceKernelGetModuleListInternal),
    NUE_PS4_EXPORT(sceKernelGetModuleInfo), NUE_PS4_EXPORT(sceKernelGetModuleInfoInternal), NUE_PS4_EXPORT(sceKernelGetModuleInfoFromAddr), NUE_PS4_EXPORT(sceKernelGetModuleInfoForUnwind),
    NUE_PS4_EXPORT(sceKernelGetExecutableModuleHandle), NAMED("sceKernelInternalMemoryGetModuleSegmentInfo", internal_module_segment), NUE_PS4_EXPORT(dynlib_get_obj_member),
    NAMED("__elf_phdr_match_addr", elf_match_address), NAMED("__tls_get_addr", tls_get_address),
    // errors, the end
    NAMED("__error", own_error), NUE_PS4_EXPORT(sceKernelError), NUE_PS4_DATA("__stack_chk_guard", g_stack_guard), NAMED("__stack_chk_fail", stack_check_failed), NAMED("exit", title_exit),
    NAMED("_exit", title_exit_now), NUE_PS4_EXPORT_AS("abort", title_abort, Done, "stops the program with the place; no handler of SIGABRT runs"), NAMED("atexit", title_atexit),
    NAMED("__cxa_atexit", cxa_atexit), NAMED("__cxa_finalize", cxa_finalize), NUE_PS4_EXPORT_AS("__pthread_cxa_finalize", pthread_cxa_finalize, Accepted, "nothing is left to do for a module that goes"),
    // for whoever develops
    NUE_PS4_EXPORT_NOTE(sceKernelDebugOutText, "NUE's log"), NUE_PS4_EXPORT_NOTE(sceKernelPrintf, "NUE's log"),
    NUE_PS4_EXPORT_NOTE(sceKernelDebugRaiseException, "stops the program with the number and the place"),
    NUE_PS4_EXPORT_NOTE(sceKernelDebugRaiseExceptionOnReleaseMode, "stops the program with the number and the place"), NUE_PS4_EXPORT(sceKernelPrintBacktraceWithModuleInfo),
    NUE_PS4_EXPORT(sceKernelInternalHeapPrintBacktraceWithModuleInfo),
    // random numbers
    NUE_PS4_EXPORT(arc4random), NUE_PS4_EXPORT(arc4random_buf), NUE_PS4_EXPORT(arc4random_uniform), NUE_PS4_EXPORT(arc4random_stir), NUE_PS4_EXPORT(arc4random_addrandom),
    NUE_PS4_EXPORT(sceKernelUuidCreate),
    // what a C library is made with
    NUE_PS4_EXPORT_AS("_sceKernelRtldSetApplicationHeapAPI", rtld_set_heap_api, Accepted, kNoHeap), NO("sceKernelGetSanitizerMallocReplace", kNoSanitizer),
    NO("sceKernelGetSanitizerMallocReplaceExternal", kNoSanitizer), NO("sceKernelGetSanitizerNewReplace", kNoSanitizer), NO("sceKernelGetSanitizerNewReplaceExternal", kNoSanitizer),
    NO("sceKernelIsAddressSanitizerEnabled", kNoSanitizer), NUE_PS4_DATA("Need_sceLibcInternal", g_need_libc_internal), NUE_PS4_DATA("environ", g_environment),
    NUE_PS4_DATA("__progname", g_program_name), NUE_PS4_EXPORT(sceKernelGetOpenPsId),
    NUE_PS4_EXPORT_AS("syscall", title_syscall, Done, "the calls that the layer has a function for"),
};

const Export kPosix[] = {
    NUE_PS4_EXPORT_NOTE(sysctl, "the names of sysctl.cpp"), NUE_PS4_EXPORT_NOTE(sysctlbyname, "the names of sysctl.cpp"), NUE_PS4_EXPORT(sysctlnametomib), NUE_PS4_EXPORT(sysconf),
    NUE_PS4_EXPORT(getdtablesize), NUE_PS4_EXPORT(getrlimit), NUE_PS4_ACCEPTED(setrlimit, "limits stay as they are"), NUE_PS4_EXPORT_NOTE(getrusage, "the time only"),
};

// Known names of libkernel around these subjects, so that a title that calls one stops with it. Most belong to programs of the system itself.
const Export kMissing[] = {
    NUE_PS4_MISSING("sceKernelTerminateProcess"), NUE_PS4_MISSING("sceKernelTerminateSysCore"), NUE_PS4_MISSING("sceKernelIsModuleLoaded"), NUE_PS4_MISSING("sceKernelIsPs4Process"),
    NUE_PS4_MISSING("sceKernelGetPs4SystemSwVersion"), NUE_PS4_MISSING("sceKernelGetProsperoSystemSwVersion"), NUE_PS4_MISSING("sceKernelGetProcessAbiType"),
    NUE_PS4_MISSING("sceKernelGetHwModelName"), NUE_PS4_MISSING("sceKernelGetHwSerialNumber"), NUE_PS4_MISSING("sceKernelGetSubsysId"), NUE_PS4_MISSING("sceKernelGetProductStr"),
    NUE_PS4_MISSING("sceKernelGetProductCode"), NUE_PS4_MISSING("sceKernelGetPhysPageSize"), NUE_PS4_MISSING("sceKernelGetLibkernelTextLocation"), NUE_PS4_MISSING("sceKernelGetFirstImageAddr"),
    NUE_PS4_MISSING("sceKernelGetExtLibcHandle"), NUE_PS4_MISSING("sceKernelRtldControl"), NUE_PS4_MISSING("sceKernelBacktraceSelf"), NUE_PS4_MISSING("sceKernelWriteSdkEventLog"),
    NUE_PS4_MISSING("sceKernelWriteSdkEventLogV"), NUE_PS4_MISSING("sceKernelSendNotificationRequest"), NUE_PS4_MISSING("sceKernelDebugRaiseExceptionWithContext"),
    NUE_PS4_MISSING("sceKernelDebugRaiseExceptionWithInfo"), NUE_PS4_MISSING("sceKernelSetProcessName"), NUE_PS4_MISSING("sceKernelSetProcessPropertyString"),
    NUE_PS4_MISSING("sceKernelGetAppInfoByAppId"), NUE_PS4_MISSING("sceKernelGetAppState"), NUE_PS4_MISSING("sceKernelSetAppInfo"), NUE_PS4_MISSING("sceKernelGetCompiledSdkVersionByPath"),
    NUE_PS4_MISSING("sceKernelGetCompiledSdkVersionByPid"), NUE_PS4_MISSING("sceKernelGetCpuUsage"), NUE_PS4_MISSING("sceKernelGetCpuUsageAll"), NUE_PS4_MISSING("sceKernelGetCpuUsageProc"),
    NUE_PS4_MISSING("sceKernelGetCpuUsageThread"), NUE_PS4_MISSING("sceKernelGetCpuTemperature"), NUE_PS4_MISSING("sceKernelGetSocSensorTemperature"),
    NUE_PS4_MISSING("sceKernelGetSocPowerConsumption"), NUE_PS4_MISSING("sceKernelGetIdPs"), NUE_PS4_MISSING("sceKernelGetOpenPsIdForSystem"), NUE_PS4_MISSING("sceKernelSwitchToBaseMode"),
    NUE_PS4_MISSING("sceKernelSwitchToNativeMode"), NUE_PS4_MISSING("sceKernelGetCpumodeGame"), NUE_PS4_MISSING("sceKernelSetCpumodeGame"), NUE_PS4_MISSING("sceKernelGetRenderingMode"),
    NUE_PS4_MISSING("__sys_dynlib_load_prx"), NUE_PS4_MISSING("__sys_dynlib_unload_prx"), NUE_PS4_MISSING("__sys_dynlib_get_info2"), NUE_PS4_MISSING("__sys_dynlib_get_list2"),
    NUE_PS4_MISSING("__sys_randomized_path"), NUE_PS4_MISSING("__sys_is_development_mode"), NUE_PS4_MISSING("getargc"), NUE_PS4_MISSING("getargv"),
    NUE_PS4_MISSING("getsid"), NUE_PS4_MISSING("setsid"), NUE_PS4_MISSING("wait4"),
};

const Export kModuleInfo[] = {NUE_PS4_EXPORT(sceKernelGetModuleInfo2), NUE_PS4_EXPORT(sceKernelGetModuleList2)};
const Export kPlatform[] = {NO("sceKernelIsProspero", kRetail)};
const Export kPsmKit[] = {NUE_PS4_EXPORT(sceKernelGetFsSandboxRandomWord), NUE_PS4_ACCEPTED(sceKernelSetProcessProperty, "nothing reads it"), NUE_PS4_EXPORT(sceKernelGetModuleInfoFromAddr)};

const Export kSysmodule[] = {
    NUE_PS4_EXPORT_NOTE(sceSysmoduleLoadModule, "what the layer has, and what the title brings"), NUE_PS4_EXPORT(sceSysmoduleUnloadModule), NUE_PS4_EXPORT(sceSysmoduleIsLoaded),
    NUE_PS4_EXPORT(sceSysmoduleLoadModuleInternal), NUE_PS4_EXPORT(sceSysmoduleUnloadModuleInternal), NUE_PS4_EXPORT(sceSysmoduleIsLoadedInternal),
    NUE_PS4_EXPORT(sceSysmoduleLoadModuleInternalWithArg), NUE_PS4_EXPORT(sceSysmoduleUnloadModuleInternalWithArg), NUE_PS4_EXPORT(sceSysmoduleGetModuleHandleInternal),
    NUE_PS4_EXPORT(sceSysmoduleGetModuleInfoForUnwind), NUE_PS4_ACCEPTED(sceSysmoduleIsCalledFromSysModule, "no"), NUE_PS4_ACCEPTED(sceSysmoduleIsCameraPreloaded, "no"),
    NUE_PS4_ACCEPTED(sceSysmoduleMapLibcForLibkernel, "nothing to map"), NUE_PS4_ACCEPTED(sceSysmodulePreloadModuleForLibkernel, "everything is there"),
    NUE_PS4_MISSING("sceSysmoduleLoadModuleByNameInternal"), NUE_PS4_MISSING("sceSysmoduleUnloadModuleByNameInternal"),
};
const Export kRandom[] = {NUE_PS4_EXPORT(sceRandomGetRandomNumber)};
const Export kOpenPsId[] = {NUE_PS4_EXPORT_NOTE(sceKernelGetOpenPsId, "the same in every copy: nothing of the machine is in it")};
const Export kCoredump[] = {
    NUE_PS4_ACCEPTED(sceCoredumpRegisterCoredumpHandler, "never called: x64::fatal says what happened"), NUE_PS4_ACCEPTED(sceCoredumpUnregisterCoredumpHandler, ""),
    NUE_PS4_EXPORT_AS("sceCoredumpWriteUserData", only_in_the_handler, Accepted, kNoReport), NUE_PS4_EXPORT_AS("sceCoredumpAttachMemoryRegion", only_in_the_handler, Accepted, kNoReport),
    NUE_PS4_EXPORT_AS("sceCoredumpAttachMemoryRegionAsUserFile", only_in_the_handler, Accepted, kNoReport), NUE_PS4_EXPORT_AS("sceCoredumpAttachUserFile", only_in_the_handler, Accepted, kNoReport),
    NUE_PS4_EXPORT_AS("sceCoredumpAttachUserMemoryFile", only_in_the_handler, Accepted, kNoReport), NUE_PS4_EXPORT_AS("sceCoredumpSetUserDataType", only_in_the_handler, Accepted, kNoReport),
    NUE_PS4_EXPORT_AS("sceCoredumpDebugTextOut", only_in_the_handler, Accepted, kNoReport), NUE_PS4_EXPORT_AS("sceCoredumpGetStopInfoCpu", only_in_the_handler, Accepted, kNoReport),
    NUE_PS4_EXPORT_AS("sceCoredumpGetStopInfoGpu", only_in_the_handler, Accepted, kNoReport), NUE_PS4_EXPORT_AS("sceCoredumpGetThreadContextInfo", only_in_the_handler, Accepted, kNoReport),
};

template <size_t N> void add(const char* library, const char* module, const Export (&table)[N]) { add_library(library, module, table, N); }

}  // namespace

void add_process(Services& s) {
    choose_stack_guard();
    add("libkernel", "libkernel", kMissing);
    add("libkernel", "libkernel", kKernel);
    add("libkernel", "libkernel", kPosix);
    add("libScePosix", "libkernel", kPosix);
    add("libkernel_module_info", "libkernel", kModuleInfo);
    add("libkernel_cpumode_platform", "libkernel", kPlatform);
    add("libkernel_psmkit", "libkernel", kPsmKit);
    add("libSceSysmodule", "libSceSysmodule", kSysmodule);
    add("libSceRandom", "libSceRandom", kRandom);
    add("libSceOpenPsId", "libkernel", kOpenPsId);
    add("libSceCoredump", "libkernel", kCoredump);
    s.set_errno = &process::set_errno;
    s.get_errno = &process::get_errno;
    s.system_call = &process::system_call;
}

}  // namespace nue::legacy::ps4::system
