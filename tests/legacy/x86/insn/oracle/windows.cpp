// A 32-bit Windows program that names kernel32 and nothing else.
#include "oracle.hpp"

#define API extern "C" __declspec(dllimport)
typedef void* Handle;
API Handle __stdcall GetStdHandle(unsigned long);
API Handle __stdcall CreateFileA(const char*, unsigned long, unsigned long, void*, unsigned long, unsigned long, Handle);
API unsigned long __stdcall GetFileSize(Handle, unsigned long*);
API int __stdcall ReadFile(Handle, void*, unsigned long, unsigned long*, void*);
API int __stdcall WriteFile(Handle, const void*, unsigned long, unsigned long*, void*);
API void* __stdcall VirtualAlloc(void*, unsigned long, unsigned long, unsigned long);
API char* __stdcall GetCommandLineA();
API void* __stdcall AddVectoredExceptionHandler(unsigned long, long(__stdcall*)(uint32_t**));
API __declspec(noreturn) void __stdcall ExitProcess(unsigned);
extern "C" int _fltused = 0;                                             // the compiler asks for it when it sees a double, also one that is only a constant

namespace oracle {
const bool kHasFs = false, kKeepsStack = false;                          // the system writes its record below esp before anybody is asked
namespace {
const Handle kNoFile = reinterpret_cast<Handle>(-1);
Handle output = kNoFile;

// The record says a code; the vector follows from it, and for `into` from the instruction, whose code is that of a quotient that is too large.
uint32_t vector_of(const uint32_t* record) {
    const uint8_t* const at = reinterpret_cast<const uint8_t*>(record[3]);
    switch (record[0]) {
    case 0xC0000094: return 0;
    case 0xC0000095: return at[0] == 0xCE || at[-1] == 0xCE ? 4 : 0;
    case 0x80000003: return 3;
    case 0xC000008C: return 5;
    case 0xC000001D: return 6;
    case 0xC0000005: return record[6] == 0xFFFFFFFF ? 13 : 14;           // a fault without an address
    case 0xC000008D: case 0xC000008E: case 0xC000008F: case 0xC0000090: case 0xC0000091: case 0xC0000092: case 0xC0000093: return 16;
    default: return record[0];
    }
}
long __stdcall on_exception(uint32_t** pointers) {                      // record, context
    uint32_t& eip = pointers[1][0xB8 / 4];
    if (eip - kCode > 0x01000000) lost(eip);
    board().state.vector = vector_of(pointers[0]);
    eip = reinterpret_cast<uint32_t>(&leave_case);
    return -1;
}

const char* argument(char*& line) {                                     // the next one; its quotes go
    while (*line == ' ') ++line;
    const char end = *line == '"' ? '"' : ' ';
    if (end == '"') ++line;
    const char* const begin = line;
    while (*line && *line != end) ++line;
    if (*line) *line++ = 0;
    return begin;
}
}  // namespace

bool map(uint32_t at, uint32_t bytes, bool execute) {
    void* const p = reinterpret_cast<void*>(at);
    return VirtualAlloc(p, bytes, 0x3000, execute ? 0x40 : 4) == p;
}
uint8_t* load(const char* path, uint32_t& bytes) {
    const Handle file = CreateFileA(path, 0x80000000, 1, nullptr, 3, 0, nullptr);
    if (file == kNoFile) return nullptr;
    bytes = GetFileSize(file, nullptr);
    uint8_t* const memory = static_cast<uint8_t*>(VirtualAlloc(nullptr, bytes + 1, 0x3000, 4));
    unsigned long done = 0;
    return memory && ReadFile(file, memory, bytes, &done, nullptr) && done == bytes ? memory : nullptr;
}
bool create(const char* path) { return (output = CreateFileA(path, 0x40000000, 0, nullptr, 2, 0x80, nullptr)) != kNoFile; }
bool write(const void* data, uint32_t bytes) {
    unsigned long done = 0;
    return WriteFile(output, data, bytes, &done, nullptr) && done == bytes;
}
void print(const char* text) {
    unsigned long n = 0, done = 0;
    while (text[n]) ++n;
    WriteFile(GetStdHandle(static_cast<unsigned long>(-11)), text, n, &done, nullptr);
}
void stop(int code) { ExitProcess(unsigned(code)); }
void catch_faults() { AddVectoredExceptionHandler(1, on_exception); }

}  // namespace oracle

extern "C" [[gnu::used, gnu::force_align_arg_pointer]] void begin() {
    char* line = GetCommandLineA();
    oracle::argument(line);
    const char* const vectors = oracle::argument(line);
    const char* const answers = oracle::argument(line);
    if (!*answers) { oracle::print("oracle <vectors> <answers>\n"); oracle::stop(2); }
    oracle::stop(oracle::run(vectors, answers));
}
