// The C programs, recompiled, against the same source compiled for this host: they have to print the same text. And the analysis against the linker, whose map has every
// function there is.
//
//   <test> <folder> <program>        or `functions`
#include "legacy/x86/guest_host.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

extern const nue::legacy::x86::X86Module guest_module;
extern "C" int run_program(int which, char* out, int size);             // programs/output.c, for the host

namespace {
using namespace x86_test;

constexpr uint32_t kText = 0x00A00000, kTextBytes = 0x20000;
const char* const kPrograms[] = {"checksums", "sorting", "wide_numbers", "matrices", "strings", "function_pointers", "switches", "conversions", "exceptions"};
const char* const kExceptions = "2\nf11\n12n1102\nf12n1111\nff12x11100\n500\n11 -1\n1000\n55 50\nf11\n";      // no other host has __try

// A fault of the processor goes to the program's own handlers, as the kernel sends it.
struct Faults : Machine {
    uint32_t raise_exception = 0;
    void raise(X86Context& ctx, uint32_t address, uint32_t status) override {
        if (!raise_exception) return Machine::raise(ctx, address, status);
        call_guest(ctx, raise_exception, {status});
    }
};

bool same_text(const std::string& got, const std::string& want) {
    if (got == want) return true;
    std::istringstream a(got), b(want);
    std::string x, y;
    for (int line = 1, shown = 0; shown < 8; ++line) {
        const bool more_a = bool(std::getline(a, x)), more_b = bool(std::getline(b, y));
        if (!more_a && !more_b) break;
        if (more_a == more_b && x == y) continue;
        ++shown;
        std::printf("  line %d\n    recompiled: %s\n    this host:  %s\n", line, more_a ? x.c_str() : "(over)", more_b ? y.c_str() : "(over)");
    }
    return false;
}

int run(const std::string& folder, int which) {
    GuestHost guest;
    Faults machine;
    if (!guest.open(folder, guest_module, &machine)) return 1;
    if (NUE_FAILED(guest.memory->commit(kText, kTextBytes, nue::legacy::kPageReadWrite))) return 1;
    const uint32_t entry = guest_module.entry, esp = guest.ctx.esp.u32;
    machine.raise_exception = call_guest(guest.ctx, entry, {uint32_t(-1), 0, 0});
    const uint32_t count = call_guest(guest.ctx, entry, {uint32_t(which), kText, kTextBytes});
    if (count > kTextBytes) { std::printf("  the guest answered %08x\n", unsigned(count)); return 1; }
    const std::string got(reinterpret_cast<const char*>(guest.memory->base() + kText), count);
    std::string want;
    if (std::strcmp(kPrograms[which], "exceptions") == 0) want = kExceptions;
    else {
        std::vector<char> text(kTextBytes);
        const int n = run_program(which, text.data(), int(text.size()));
        want.assign(text.data(), n > 0 ? size_t(n) : 0);
    }
    bool good = same_text(got, want);
    if (want.size() < 20) { std::printf("  the program says nothing\n"); good = false; }
    // What a function has to leave as it found it: the stack, the chain of frames, the x87 stack.
    if (guest.ctx.esp.u32 != esp || guest.get(GuestHost::kBlock) != 0xFFFFFFFF || guest.ctx.fempty != 0xFF) {
        std::printf("  esp %08x, chain %08x, x87 registers in use %02x\n", unsigned(guest.ctx.esp.u32), unsigned(guest.get(GuestHost::kBlock)), unsigned(uint8_t(~guest.ctx.fempty)));
        good = false;
    }
    std::printf("%s: %zu characters, %s\n", kPrograms[which], want.size(), good ? "the same" : "WRONG");
    return good ? 0 : 1;
}

// Whether anything calls the function at `address` or has its address as a word. What is left is reached by jumps alone, as part of the function that jumps, or not at all.
bool is_named(const Program& p, uint32_t address) {
    for (const Section& s : p.sections)
        for (size_t at = 0; at + 4 <= s.bytes.size(); ++at) {
            const uint32_t v = uint32_t(s.bytes[at]) | uint32_t(s.bytes[at + 1]) << 8 | uint32_t(s.bytes[at + 2]) << 16 | uint32_t(s.bytes[at + 3]) << 24;
            if (v == address || (s.execute && at && s.bytes[at - 1] == 0xE8 && s.address + uint32_t(at) + 4 + v == address)) return true;
        }
    return false;
}

// Lines of the map: " 0001:00000120       _name       0000000000011120     output.obj".
int functions(const std::string& folder) {
    std::ifstream map(folder + "/guest.map");
    Program program;
    std::string error;
    if (!load(folder + "/program", program, &error)) { std::printf("  %s\n", error.c_str()); return 1; }
    std::set<uint32_t> found;
    for (uint32_t n = 0; n < guest_module.function_count; ++n) found.insert(guest_module.functions[n].guest);
    std::set<uint32_t> known;
    int missing = 0, unnamed = 0;
    for (std::string line; std::getline(map, line);) {
        std::istringstream words(line);
        std::string place, name, address;
        if (!(words >> place >> name >> address) || place.rfind("0001:", 0) != 0 || place.size() != 13 || address.size() < 8) continue;
        if (name.rfind("$ehgcr", 0) == 0 || name == ".text") continue;   // where an __except block begins, and the section itself
        const uint32_t at = uint32_t(std::strtoull(address.c_str(), nullptr, 16));
        if (!known.insert(at).second || found.contains(at)) continue;
        const bool named = is_named(program, at);
        std::printf("  %s: %08x %s\n", named ? "MISSING" : "nothing calls or names", unsigned(at), name.c_str());
        ++(named ? missing : unnamed);
    }
    // Places to resume at are none of the linker's functions. Anything else is a guess that was wrong.
    int places = 0, wrong = 0;
    for (uint32_t n = 0; n < guest_module.function_count; ++n) {
        const X86FunctionEntry& f = guest_module.functions[n];
        if (f.kind == kFunctionResume) ++places;
        else if (!known.contains(f.guest)) { ++wrong; std::printf("  no function: %08x\n", unsigned(f.guest)); }
    }
    std::printf("functions: %zu in the linker's map; %d that something calls or names not found, %d that nothing does; %d found that are none; %d places to resume at\n", known.size(), missing, unnamed, wrong, places);
    return missing || wrong || known.size() < 60 ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try {
        if (std::strcmp(argv[2], "functions") == 0) return functions(argv[1]);
        for (int n = 0; n < int(std::size(kPrograms)); ++n) if (std::strcmp(argv[2], kPrograms[n]) == 0) return run(argv[1], n);
    } catch (const std::exception& e) {
        std::printf("  %s\n", e.what());
        return 1;
    }
    std::printf("no program %s\n", argv[2]);
    return 2;
}
