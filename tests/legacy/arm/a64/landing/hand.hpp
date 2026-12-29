// What the tests of the 64-bit run time share: a thread of the guest, modules without the recompiler, functions of the guest written by hand, and stops that are caught.
#pragma once
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/arm/stop.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace hand {
using namespace nue::legacy::arm;
using U128 = unsigned __int128;

inline uint64_t address(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }
template <class T> T* pointer(uint64_t v) { return reinterpret_cast<T*>(uintptr_t(v)); }
template <class T> T peek(uint64_t v) { T t; std::memcpy(&t, pointer<const void>(v), sizeof t); return t; }
template <class T> void poke(uint64_t v, const T& t) { std::memcpy(pointer<void>(v), &t, sizeof t); }

template <size_t n> A64Module module_of(const char* name, const A64Entry (&entries)[n], uint32_t bytes) {
    return {kA64CodeVersion, name, 0, nullptr, 0, bytes, entries, uint32_t(n), nullptr, 0, nullptr};
}
template <size_t n, size_t k> A64Module module_of(const char* name, const A64Entry (&entries)[n], const A64ResumePoint (&resumes)[k], uint32_t bytes) {
    return {kA64CodeVersion, name, 0, nullptr, 0, bytes, entries, uint32_t(n), resumes, uint32_t(k), nullptr};
}

// One thread of the guest, on a stack of its own, over a table that it may share.
class Thread {
public:
    A64Context c;
    explicit Thread(A64Code& code, const A64Host& host = a64_default_host(), size_t stack = 1 << 20) : stack_(stack / 16) {
        a64_clear(c, host, code);
        c.x[31] = top();
    }
    uint64_t top() const { return (address(stack_.data()) + stack_.size() * 16 - 1024) & ~uint64_t(15); }       // the arguments of whoever called the first function lie above
private:
    std::vector<U128> stack_;
};

// The text with which something stopped; "" when it did not.
template <class F> std::string stopped(F&& f) {
    const StopHandler before = set_stop_handler([](const char* text) { throw std::runtime_error(text); });
    std::string said;
    try { f(); } catch (const std::runtime_error& e) { said = e.what(); }
    set_stop_handler(before);
    return said;
}
inline bool is(const std::string& text, const char* wanted) {               // CHECK_STR keeps pointers, and the texts here are made on the spot
    if (text == wanted) return true;
    std::printf("  is:     %s\n  wanted: %s\n", text.c_str(), wanted);
    return false;
}
inline bool has(const std::string& text, const std::string& part) {
    if (text.find(part) != std::string::npos) return true;
    std::printf("  not said: %s\n  in: %s\n", part.c_str(), text.c_str());
    return false;
}

// How much of the host's stack is between the lowest and the highest place that anybody looked from.
struct HostStack {
    uintptr_t low = ~uintptr_t(0), high = 0;
    [[gnu::always_inline]] void look() {
        const auto here = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
        low = std::min(low, here);
        high = std::max(high, here);
    }
    size_t used() const { return high < low ? 0 : size_t(high - low); }
};

// A program that the recompiler translated, in memory as a loader puts it there: at a multiple of 64 KiB, its segments, and the words that hold addresses of its own.
class Loaded {
public:
    Program program;
    uint64_t base = 0, end = 0;
    Loaded(const std::filesystem::path& folder, const char* name, const A64Module& module) : module_(module) {
        std::string error;
        if (!nue::legacy::arm::load(folder / name, program, &error)) throw std::runtime_error(error);
        if (module.code_hash != code_hash(program)) throw std::runtime_error("the code is of another program");
        for (const Segment& s : program.segments) end = std::max<uint64_t>(end, s.address + std::max<uint64_t>(s.size, s.bytes.size()));
        memory_.resize(end + 65536);
        base = (address(memory_.data()) + 65535) & ~uint64_t(65535);
        for (const Segment& s : program.segments) if (!s.bytes.empty()) std::memcpy(pointer<void>(base + s.address), s.bytes.data(), s.bytes.size());
        for (const Pointer& p : program.pointers) poke<uint64_t>(base + p.at, base + p.target);
    }
    const A64Module& module() const { return module_; }
    uint64_t at(const std::string& name) const {
        for (const Function& f : program.functions) if (f.name == name) return base + f.address;
        throw std::runtime_error("no function " + name);
    }
private:
    const A64Module& module_;
    std::vector<uint8_t> memory_;
};

}  // namespace hand
