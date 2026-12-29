// What compiled code and a C library ask of libkernel before main: the canary of the stack, thread-local variables, the hooks of the heap, the questions of the sanitizers.
#include "process/functions.hpp"
#include "process/random.hpp"

#include "nue_legacy/ps4/bridge/thread.hpp"

#include <cstring>

namespace nue::legacy::ps4::system::process {

uint64_t g_stack_guard = 0;
uint32_t g_need_libc_internal = 1;
namespace { char* g_no_environment[1] = {nullptr}; }
char** g_environment = g_no_environment;
const char* g_program_name = "eboot.bin";

// The lowest byte is 0, so that a text that runs out of its buffer ends there before it can copy the canary.
void choose_stack_guard() { while (!(g_stack_guard >> 8)) { random_bytes(&g_stack_guard, sizeof g_stack_guard); g_stack_guard &= ~uint64_t(0xFF); } }

void* tls_get_address(X64Context& c, const TlsIndex* index) {
    const uint64_t* const blocks = current_thread().tcb->dtv;               // [1] how many modules there are, then a block for each
    if (index->module && index->module <= blocks[1] && blocks[1 + index->module]) return tls_address(uint32_t(index->module), index->offset);
    char place[128];
    x64::fatal("no image has thread-local variables with the number %llu (__tls_get_addr, called from %s)", static_cast<unsigned long long>(index->module),
               x64::describe(x64_load_plain<uint64_t>(c.r[RSP]), place, sizeof place));
}

// malloc, free and their relatives of the title's C library. The console's linker allocates with them what it needs for modules loaded later; this layer has memory of its own.
void rtld_set_heap_api(const uint64_t*) {}
void pthread_cxa_finalize(uint64_t) {}
int32_t answer_no() { return 0; }

// Whether the address belongs to the code of the module; for the unwinder of a C library.
int32_t elf_match_address(const ModuleInfoEx* module, uint64_t address) {
    if (!module) return 0;
    for (uint32_t i = 0; i < module->segment_count && i < kSegments; ++i) {
        const SegmentInfo& s = module->segments[i];
        if ((s.protection & 4) && address - s.address < s.bytes) return 1;
    }
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
