# system/process

What a PlayStation 4 title knows about itself and its console: its parameters, its modules and the system's while it runs, errno, random numbers, what the kernel answers under a name, the
way out, the messages for developers, and the `syscall` instruction. Most of it is what a C library asks of libkernel before `main`.

| file | what it has |
|---|---|
| `functions.hpp`, `types.hpp`, `exports.cpp` | the declarations by file; the structures a title passes; the tables, and what this part answers of the bridge's services |
| `model`, `identity` | which console this is, its system's version and processors; the numbers of the process, its name, what the console's shell would know of it |
| `title_parameters.hpp` | **for the whole layer**: `param.sfo` of the title, read once, and `title_id()` |
| `modules`, `module_info` | loading, starting, stopping and unloading by path; functions by name; lists and descriptions, among them the unwinder's way to `.eh_frame` |
| `loads.hpp` | **for a part that loads modules**: `load_and_start` and `stop_and_unload`, which count |
| `system_modules` | the console's own modules, which have no file here and still a handle, a name and functions |
| `sysmodule`, `sysmodule_table` | libSceSysmodule: the same by number |
| `errno.hpp`, `runtime` | errno of each thread; the canary of the stack, `__tls_get_addr`, the questions of the sanitizers |
| `exit.hpp` | **for a C library**: the functions of `atexit` and `__cxa_atexit`, and the end of the title with them |
| `random.hpp` | **for whoever needs bytes that nobody can guess**: ChaCha20 (RFC 8439) with a key from the host |
| `format.hpp` | **for a part that prints**: a `printf` over the title's arguments |
| `debug`, `log.hpp` | text for the debugger's console, which goes to NUE's log; errors a title stops itself with; `log_once` |
| `sysctl`, `resources` | `sysctl` by name and by number; `sysconf`, limits, the time used |
| `system_calls`, `system_call_table` | the `syscall` instruction and the function `syscall`: numbers, and the function of the layer behind each |
| `plain_answers.cpp` | libSceCoredump, libSceOpenPsId |

## Modules

Recompiled code is part of the program, so no file is read when a title loads a module: the host program gives every module of the title to `load_module` before `start_title`, also those that
the title loads by itself. They are linked, and wait. `sceKernelLoadStartModule` finds one by the name of its file and starts it. A path nobody has given is `ENOENT`, with a line in the log
that says which file to recompile.

The title sees its program, what that needs and what it has loaded since; the others are not in its lists, and asking for their handle is `ESRCH`. Loading one again counts, and the last unload
stops it. If its start answers less than 0, loading is `EINVAL` and the answer is written back.

The console's own modules have handles from `0x2001` (libkernel) on. `sceKernelDlsym` finds the functions of the layer with them, and one that is missing is `ESRCH` with its name in the log.

## System calls

`x64_syscall` arrives here with the number in rax. The table says which function of the layer does the same; it is found by its name, whichever folder has it. An error comes back as the kernel
gives it: its number in rax and the carry set. errno does not change. A number without a function stops the title with the number and its name.

## Functions

| functions | state |
|---|---|
| `sceKernelGetProcParam`, `GetCompiledSdkVersion`, `GetSystemSwVersion`, `GetAllowedSdkVersionOnSystem`, `IsNeoMode`, `HasNeoMode`, `IsAuthenticNeo`, `SwitchToNeoMode`, `IsCEX`, `GetMainSocId`, `GetCpuFrequency`, `GetCpumode`, `GetCurrentCpu`; `sceKernelIsDevKit` and the other questions about consoles for developers, whose answer is no | implemented |
| `getpid`, `getppid`, `getuid`, `getgid` and their `e`; `issetugid`; `sceKernelGetProcessName`, `GetAppInfo`, `GetProcessType`, `TitleWorkaroundIsEnabled`, `IsInSandbox`, `GetFsSandboxRandomWord`; `get_authinfo` | implemented |
| `sceKernelLoadStartModule`, `StopUnloadModule`, `Dlsym`, `GetModuleList`, `GetModuleInfo`, their `2` and `Internal`, `GetModuleInfoFromAddr`, `GetModuleInfoForUnwind`; `dynlib_get_obj_member`, `__elf_phdr_match_addr` | implemented; `flags` and `option` must be 0, as on the console |
| `sceSysmoduleLoadModule`, `UnloadModule`, `IsLoaded`, their `Internal` and `InternalWithArg`; `GetModuleHandleInternal`, `GetModuleInfoForUnwind` | implemented; the two `ByNameInternal` missing |
| `__error`, `sceKernelError`, `__stack_chk_guard`, `__stack_chk_fail`, `__tls_get_addr`, `environ`, `__progname`, `Need_sceLibcInternal` | implemented; the environment is empty |
| `exit`, `_exit`, `abort`, `atexit`, `__cxa_atexit`, `__cxa_finalize` | implemented |
| `sceKernelDebugOutText`, `Printf`, `DebugRaiseException`, `DebugRaiseExceptionOnReleaseMode`, `PrintBacktraceWithModuleInfo` | implemented |
| `arc4random`, `_buf`, `_uniform`, `_stir`, `_addrandom`; `sceKernelUuidCreate`; `sceRandomGetRandomNumber` | implemented |
| `sysctl`, `sysctlbyname`, `sysctlnametomib` | implemented for the 23 names of `sysctl.cpp`; another one is `ENOENT` and a line in the log |
| `sysconf`, `getdtablesize`, `getrlimit`, `getrusage` | implemented; of `getrusage` only the time |
| `sceKernelGetOpenPsId` | implemented: the same number in every copy, with nothing of the machine in it |
| `syscall`, and the instruction | implemented for what the layer has a function for |
| `setrlimit`, `sceKernelSetProcessProperty`, `_sceKernelRtldSetApplicationHeapAPI`, `__pthread_cxa_finalize`, `__sys_regmgr_call`, libSceCoredump | accepted: they answer as the console would, and nothing follows |
| `getargc`, `getargv`, `getsid`, `setsid`, `wait4`, and some fifty more of programs of the system itself (`kMissing` in `exports.cpp`) | missing: a title that calls one stops with its name |

## Where it is not the console

Known differences:

- The system says version 9.00, or the version the title was made for if that is newer.
- `sceKernelGetCurrentCpu` gives each thread one of the processors that it may use, always the same: not where the host runs it.
- `abort` stops the program and says from where; no handler of `SIGABRT` runs.
- A title that raises an error for the debugger is stopped with the number, the place and the functions that were running. Three warnings of the graphics libraries only go to the log, as on
  the console.
- The function a title gives to libSceCoredump is never called, because there is no report to add to.
- `%Lf` ends the text that `sceKernelPrintf` writes there: a `long double` is not read.
- `getrusage` counts as if the process always had one processor.

Not known from a console, and decided here:

- `sceKernelGetCpumode` reads two bits of `ATTRIBUTE` in `param.sfo`: seven processors, or the title chooses.
- Names of `sysctl` that a kernel numbers when it starts have the numbers of this layer.
- The handles of the console's other modules follow libkernel's in the order in which the title asks for them.

## nue_ps4_imports

`../tools/imports.cpp`: `nue_ps4_imports <eboot.bin or prx>...` reads the images of a title and prints a table in Markdown for each library they import from: the functions, and which of them the
layer has, accepts or misses. Images given together answer for each other. The last line has the totals. It reads files that are already decrypted, and runs nothing of them.

## Tests

`tests/legacy/ps4/system/test_process.cpp` calls the functions as a title does, and the instruction through `x64_syscall`: registers and errno as they were, errors with the carry, numbers that
stop. Then it runs a title of three images made by hand. The program loads a module by name whose start refuses, and then one that starts; it asks for its functions, unloads it as often as it
loaded it, and ends with `exit`; what ran is compared in its order. `nue_test_legacy_ps4_system_imports` runs the tool on an image which that test writes.

They cannot say whether the model is right about the console. The rules come from the source of FreeBSD 9, whose kernel the console's descends from, and for what is the console's own from
published research (`docs/THIRD_PARTY_PS4.md`); no console has been asked.
