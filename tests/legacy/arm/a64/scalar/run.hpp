// The guest of these tests in memory, where its cases expect it.
#pragma once
#include "a64/scalar/cases.hpp"
#include "guest.h"
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/arm/a64/integer.h"
#include "nue_test.h"

#include <stdexcept>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace a64_run {

using namespace nue::legacy::arm;

// Memory at an address, or null when somebody has it.
inline uint8_t* map_at(uint64_t address, size_t bytes) {
#if defined(_WIN32)
    return static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(address), bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
#else
    void* const p = mmap(reinterpret_cast<void*>(address), bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    if (p == reinterpret_cast<void*>(address)) return static_cast<uint8_t*>(p);
    munmap(p, bytes);
    return nullptr;
#endif
}

struct Stopped { A64Stop why; uint64_t address, what; };                             // what A64Host::stop throws here
[[noreturn]] inline void throw_stop(A64Context&, A64Stop why, uint64_t address, uint64_t what) { throw Stopped{why, address, what}; }

class Guest {
public:
    static constexpr uint32_t kBytes = 0x91000;
    Program program;
    A64Code code;
    A64Host host = a64_default_host();
    A64Context c;
    uint64_t base = 0;

    explicit Guest(const std::filesystem::path& folder) {
        std::string error;
        if (!load(folder / "guest", program, &error)) throw std::runtime_error(error);
        if (guest_module.code_hash != code_hash(program)) throw std::runtime_error("the code is of another program");
        host.stop = &throw_stop;
        a64_clear(c, host, code);
    }
    void place(uint64_t at) {                                                        // as a loader does: the bytes, then the pointers
        if (!map_at(at, kBytes)) throw std::runtime_error("no memory at the address of the tests");
        base = at;
        for (const Segment& s : program.segments) std::memcpy(reinterpret_cast<void*>(base + s.address), s.bytes.data(), s.bytes.size());
        for (const Pointer& p : program.pointers) { const uint64_t v = base + p.target; std::memcpy(reinterpret_cast<void*>(base + p.at), &v, 8); }
        code.attach(guest_module, base);
        c.x[31] = uint64_t(reinterpret_cast<uintptr_t>(stack_ + sizeof stack_ - 64));
    }
    uint64_t at(const std::string& name) const {
        for (const Function& f : program.functions) if (f.name == name) return base + f.address;
        throw std::runtime_error("no function " + name);
    }
    template <class R = uint64_t, class... A> R call(const char* name, A... a) { return a64_call<R>(c, at(name), a...); }
private:
    alignas(16) uint8_t stack_[65536];
};

void hand_written(const std::filesystem::path& folder, const std::string& name);     // hand.cpp
bool on_this_processor(const std::filesystem::path& folder);                         // native.cpp

}  // namespace a64_run
