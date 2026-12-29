// The recompiled guest and its image in memory.
#pragma once
#include "guest.h"
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/arm/a64/float.h"

#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace float_test {

class Guest {
public:
    nue::legacy::arm::Program program;
    nue::legacy::arm::A64Code code;
    nue::legacy::arm::A64Host host = nue::legacy::arm::a64_default_host();
    nue::legacy::arm::A64Context c;
    uint64_t base;

    explicit Guest(const std::filesystem::path& folder) {
        std::string error;
        if (!load(folder / "guest", program, &error)) throw std::runtime_error(error);
        if (guest_module.code_hash != code_hash(program)) throw std::runtime_error("the code is of another program");
        const std::vector<uint8_t>& bytes = program.segments[0].bytes;
        image_.resize(size_t(program.segments[0].size) + 0x1000);
        base = (uint64_t(reinterpret_cast<uintptr_t>(image_.data())) + 0xFFF) & ~uint64_t(0xFFF);
        std::memcpy(reinterpret_cast<void*>(uintptr_t(base)), bytes.data(), bytes.size());
        code.attach(guest_module, base);
        a64_clear(c, host, code);
        c.x[31] = uint64_t(reinterpret_cast<uintptr_t>(stack_ + sizeof stack_ - 64));
    }
    uint64_t at(const std::string& name) const {
        for (const nue::legacy::arm::Function& f : program.functions) if (f.name == name) return base + f.address;
        throw std::runtime_error("no function " + name);
    }
    template <class R, class... A> R call(const char* name, A... a) { return nue::legacy::arm::a64_call<R>(c, at(name), a...); }
private:
    std::vector<uint8_t> image_;
    alignas(16) uint8_t stack_[65536];
};

}  // namespace float_test
