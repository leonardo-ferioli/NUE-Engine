// The guest of the recompiler's test of interrupts, with one race put right that only an interpreter can lose. Its handler reads a sum, adds to it and turns interrupts off before it
// stores: recompiled code has no poll between those instructions, the interpreter has one at each, and what an interrupt adds there is lost, as on the console. Here interrupts go off first.
#define main recompiled_guest
#include "a32/interrupt/guest.cpp"
#undef main

#include <cstring>

static bool put_right(Program& p) {
    constexpr uint32_t kThere[] = {0xE5941004, 0xE0811000, 0xE321F09F}, kWanted[] = {0xE321F09F, 0xE5941004, 0xE0811000};         // ldr r1, [r4, #4]; add r1, r1, r0; msr cpsr_c, #0x9F
    std::vector<uint8_t>& bytes = p.segments.at(0).bytes;
    int found = 0;
    for (size_t at = 0; at + sizeof kThere <= bytes.size(); at += 4) {
        if (std::memcmp(&bytes[at], kThere, sizeof kThere)) continue;
        std::memcpy(&bytes[at], kWanted, sizeof kWanted);
        ++found;
    }
    return found == 1;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Program four = program("interrupt4", Isa::V4T), five = program("interrupt5", Isa::V5TE);
    std::string error = "the handler is not what it was: look at tests/legacy/arm/a32/interrupt/guest.cpp";
    const std::filesystem::path folder = argv[1];
    if (put_right(four) && put_right(five) && save(four, folder / "interrupt4", &error) && save(five, folder / "interrupt5", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
