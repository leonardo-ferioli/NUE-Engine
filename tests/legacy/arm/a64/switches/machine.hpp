// A module of a guest in memory, as the loader of a console puts it there, and calls into it.
#pragma once
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/arm/program.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>

namespace a64_test {

struct Stopped { nue::legacy::arm::A64Stop why; uint64_t address, what; };
[[noreturn]] inline void throw_stop(nue::legacy::arm::A64Context&, nue::legacy::arm::A64Stop why, uint64_t address, uint64_t what) { throw Stopped{why, address, what}; }

class Machine {
public:
    nue::legacy::arm::A64Code code;
    nue::legacy::arm::A64Host host = nue::legacy::arm::a64_default_host();
    nue::legacy::arm::A64Context c;
    uint64_t base = 0, stack = 0;
    std::optional<Stopped> stopped;                             // why the last call ended early

    Machine(const nue::legacy::arm::Program& program, const nue::legacy::arm::A64Module& module) {
        uint64_t end = 0;
        for (const nue::legacy::arm::Segment& s : program.segments) end = std::max<uint64_t>(end, s.address + std::max<uint64_t>(s.size, s.bytes.size()));
        memory_.reset(new uint8_t[end + kPage + kStack]());
        base = (uint64_t(reinterpret_cast<uintptr_t>(memory_.get())) + kPage - 1) & ~uint64_t(kPage - 1);
        for (const nue::legacy::arm::Segment& s : program.segments) if (!s.bytes.empty()) std::memcpy(at(s.address), s.bytes.data(), s.bytes.size());
        for (const nue::legacy::arm::Pointer& p : program.pointers) { const uint64_t v = base + p.target; std::memcpy(at(p.at), &v, 8); }
        host.stop = &throw_stop;
        code.attach(module, base);
        nue::legacy::arm::a64_clear(c, host, code);
        stack = (base + end + kStack - 256) & ~uint64_t(63);
        c.x[31] = stack;
    }
    void* at(uint64_t offset) const { return reinterpret_cast<void*>(uintptr_t(base + offset)); }
    template <class... A> uint64_t call(uint64_t offset, A... a) {
        stopped.reset();
        c.x[31] = stack;
        try { return nue::legacy::arm::a64_call<uint64_t>(c, base + offset, a...); } catch (const Stopped& s) { stopped = s; return ~uint64_t(0); }
    }
private:
    static constexpr size_t kPage = 65536, kStack = 262144;
    std::unique_ptr<uint8_t[]> memory_;
};

}  // namespace a64_test
