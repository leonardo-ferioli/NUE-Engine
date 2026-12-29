// Who the title is to the system: numbers of the process and its user, its name, its kind, what the console's shell would have noted about it.
#include "process/functions.hpp"
#include "process/log.hpp"
#include "process/title_parameters.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace nue::legacy::ps4::system::process {
namespace {

constexpr int32_t kApplication = 1;                                         // the number of the title among the console's applications
bool own(int32_t process) { return process == kProcessId; }

}  // namespace

int32_t getpid() { return kProcessId; }
int32_t getppid() { return 1; }
int32_t getuid() { return 1; }
int32_t geteuid() { return 1; }
int32_t getgid() { return 1; }
int32_t getegid() { return 1; }
int32_t issetugid() { return 0; }

int32_t sceKernelGetProcessName(int32_t process, char* out) {
    if (!own(process)) return kernel_error(kESRCH);
    if (!out) return kernel_error(kEFAULT);
    const Module* const p = module_by_handle(0);
    std::string name = p ? p->path.substr(p->path.find_last_of('/') + 1) : std::string("eboot.bin");
    name.resize(std::min<size_t>(name.size(), 31));
    std::memcpy(out, name.c_str(), name.size() + 1);
    return 0;
}

int32_t sceKernelGetAppInfo(int32_t process, AppInfo* out) {
    if (!own(process)) return kernel_error(kEPERM);
    if (!out) return 0;
    AppInfo info{};
    info.app = kApplication;
    const std::string id = title_id();
    std::memcpy(info.title_id, id.data(), std::min(id.size(), sizeof info.title_id - 1));
    info.has_param_sfo = !title_parameters().texts.empty() || !title_parameters().numbers.empty();
    info.attribute = static_cast<int32_t>(title_parameters().number("ATTRIBUTE"));
    *out = info;
    return 0;
}
int32_t sceKernelGetProcessType(int32_t process) { return own(process) ? 0 : kernel_error(kESRCH); }          // 0: a title, which has the screen and most of the memory
int32_t get_process_type_info(ProcessTypeInfo* out) {
    if (!out) return posix_error(kEFAULT);
    if (out->bytes != sizeof *out) return posix_error(kEINVAL);
    *out = {sizeof *out, 0, 0};
    return 0;
}

// Changes that the console's shell applies to single titles by their id. There are none here.
int32_t sceKernelTitleWorkaroundIsEnabled(const TitleWorkaround* workaround, uint32_t bit, int32_t* out) {
    if (!workaround || !out) return kernel_error(kEFAULT);
    if (bit >= 0x3A) return kernel_error(kEINVAL);
    *out = int32_t(workaround->bits[0] >> bit & 1);
    return 0;
}

int32_t sceKernelIsInSandbox() { return 1; }
const char* sceKernelGetFsSandboxRandomWord() { return "sys"; }             // the folder of the system's files as a title sees them: "/sys/common/lib"

int32_t sceKernelSetProcessProperty() { return 0; }

// Rights of the process. The one bit that titles look for says that it is an ordinary one.
int32_t get_authinfo(int32_t process, uint64_t* out) {
    constexpr size_t kWords = 0x88 / 8;
    if (!out) return posix_error(kEPERM);
    if (process && !own(process)) return posix_error(kESRCH);
    std::fill_n(out, kWords, 0);
    out[1] = 0x2000000000000000;
    return 0;
}

// The console's registry, which has the user's settings. None of it is here; what of it a title needs comes from libSceSystemService.
int32_t registry_call(int32_t operation, int32_t key, int32_t* result, void*, uint64_t) {
    char text[96];
    std::snprintf(text, sizeof text, "the registry of the console is not here (operation %d, entry %08x)", operation, static_cast<unsigned>(key));
    log_once(text);
    if (result) *result = kENOENT;
    return posix_error(kENOENT);
}

}  // namespace nue::legacy::ps4::system::process
