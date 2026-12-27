// Runs the recorded instructions of a 386, recompiled: registers, flags and every byte of memory that changed.
#include "moo.hpp"

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/module.h"
#include "nue_legacy/x86/x87.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

extern const nue::legacy::x86::X86Module moo_module;

// An instruction that goes outside of the machine's 16 MiB ends the test, with its name.
static moo::Test running;
static void on_fault(int) {
    std::printf("  %s test %u: %s: outside of memory\n", running.file, unsigned(running.index), running.text);
    std::fflush(stdout);
    std::_Exit(1);
}

int main(int argc, char** argv) {
    using namespace nue::legacy::x86;
    if (argc != 2) return 2;
    std::ifstream in(std::string(argv[1]) + "/moo.tests", std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create();
    if (data.size() < sizeof(moo::Head) || !memory || NUE_FAILED(memory->commit(0, 0x1000000, nue::legacy::kPageReadWrite))) { std::printf("no tests, or no memory\n"); return 1; }
    FunctionTable functions;
    Machine machine;
    X86Context c;
    x86_add_module(functions, moo_module);
    x86_init(c, memory->base(), functions, machine);
    moo::Head head;
    std::memcpy(&head, data.data(), sizeof(head));
    const char* at = data.data() + sizeof(head);
    std::map<std::string, int> wrong;
    std::signal(SIGSEGV, on_fault);
    int bad = 0;
    static constexpr const char* kNames[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
    for (uint32_t n = 0; n < head.tests; ++n) {
        moo::Test t;
        std::memcpy(&t, at, sizeof(t));
        running = t;
        at += sizeof(t);
        std::vector<uint32_t> before(t.before), after(t.after);
        std::memcpy(before.data(), at, 4 * size_t(t.before));
        at += 4 * size_t(t.before);
        std::memcpy(after.data(), at, 4 * size_t(t.after));
        at += 4 * size_t(t.after);
        for (const uint32_t m : before) memory->base()[m & 0xFFFFFF] = uint8_t(m >> 24);
        for (int r = 0; r < 8; ++r) c.r[r].slot = t.in[r];
        c.eflags = t.flags_in;
        c.fs_base = t.fs;
        c.gs_base = t.gs;
        std::string why;
        try {
            functions.find(t.address)->function(c, memory->base() + t.segment);
        } catch (const std::exception& e) {
            why = e.what();
        }
        char text[80];
        const auto differs = [&](const char* what, uint32_t got, uint32_t want) { std::snprintf(text, sizeof(text), " %s %08x not %08x", what, unsigned(got), unsigned(want)); why += text; };
        for (int r = 0; r < 8; ++r) { const uint32_t want = t.out[r] + (r == 4 ? 4 : 0); if ((c.r[r].u32 ^ want) & t.masks[r]) differs(kNames[r], c.r[r].u32, want); }
        if ((c.eflags ^ t.flags_out) & t.flags_mask) differs("flags", c.eflags & t.flags_mask, t.flags_out & t.flags_mask);
        for (const uint32_t m : after) if (const uint8_t got = memory->base()[m & 0xFFFFFF]; got != m >> 24) { std::snprintf(text, sizeof(text), " [%06x] %02x not %02x", unsigned(m & 0xFFFFFF), got, unsigned(m >> 24)); why += text; }
        for (const uint32_t m : before) memory->base()[m & 0xFFFFFF] = 0;
        for (const uint32_t m : after) memory->base()[m & 0xFFFFFF] = 0;
        if (why.empty()) continue;
        ++bad;
        if (++wrong[t.file] > 2 || bad > 150) continue;
        std::printf("  %s test %u: %s:%s\n", t.file, unsigned(t.index), t.text, why.c_str());
        std::printf("     ");
        for (int r = 0; r < 8; ++r) std::printf(" %s %08x", kNames[r], unsigned(t.in[r]));
        std::printf(" flags %08x segment %05x\n", unsigned(t.flags_in), unsigned(t.segment));
    }
    for (const auto& [file, count] : wrong) std::printf("    %s: %d\n", file.c_str(), count);
    std::printf("80386: %u recorded instructions, %d differ, in %zu files\n", unsigned(head.tests), bad, wrong.size());
    return bad || head.tests < 1000 ? 1 : 0;
}
