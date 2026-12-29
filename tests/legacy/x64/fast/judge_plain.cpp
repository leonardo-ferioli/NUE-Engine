// The judge of the instruction cases (instructions/judge.hpp) on a host that cannot ask an x86-64 processor: the ordinary translation of the same case,
// compiled into this program under the name `plain`. It says that --fast changes nothing. That the ordinary translation is right, the job `compare` of
// legacy-x64.yml says.
#include "instructions/judge.hpp"

#include "cases.h"
#include "nue_legacy/x64/runtime.hpp"
#include "plain.h"

#include <cstring>

namespace nue::x64test {
namespace {

struct Case {                                          // as run_cases.cpp has it
    uint64_t rva; const char* text; uint8_t code[16]; size_t length; uint32_t ignored_flags; const char* set; bool estimate, string; unsigned float_bytes;
};
constexpr Case kCases[] = {
#include "cases.inc"
};
X64Function* g_plain = nullptr;                        // the case that was loaded last

}  // namespace

// Of Native, what run_cases.cpp and Judge need.
Native::Native() {}
Native::~Native() {}
void Native::load(const uint8_t* code, size_t bytes) {
    g_plain = nullptr;
    for (const Case& k : kCases) {
        if (k.length != bytes || std::memcmp(k.code, code, bytes) != 0) continue;
        for (uint32_t i = 0; i < plain_function_count; ++i) if (plain_functions[i].rva == k.rva) g_plain = plain_functions[i].function;
    }
}
std::string Native::name() { return "the ordinary translation"; }

uint64_t hash_of(const uint8_t* memory, Apart) {       // nothing is set apart: both translations write 0 where the processor has its last instruction
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < kMemory; ++i) h = (h ^ memory[i]) * 0x100000001B3ull;
    return h;
}

bool Judge::open(const char*, std::string&) { return true; }
Judge::~Judge() {}
bool Judge::begin_case(bool) { return true; }          // every host has every instruction
bool Judge::trapped(bool) { return true; }

uint64_t Judge::run(const X64Context& start, X64Context& c, uint8_t* memory, Apart) {
    c = start;
    if (!g_plain) { c.r[X64_RSP] = 0; return 0; }      // shows as a difference
    plain_image = cases_image;
    const legacy::x64::HostFloatMode keep;
    g_plain(c);
    c.r[X64_RSP] -= 8;                                 // what `ret` took away
    return hash_of(memory);
}

}  // namespace nue::x64test
