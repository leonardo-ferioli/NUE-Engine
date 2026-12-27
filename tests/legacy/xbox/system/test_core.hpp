// For the tests of the kernel's functions: a console without a title, whose exports are called as recompiled code calls them, by the address in the import table and with the
// convention of the table.
#pragma once
#include "kernel.hpp"
#include "nue_test.h"

#include <cstring>
#include <span>

namespace core_test {
using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::system;
namespace x86 = nue::legacy::x86;

inline constexpr uint32_t kBack = 0x00012345;               // where the title calls from

struct Console {
    StepClock clock;
    std::vector<std::string> log;
    Bridge bridge{{.clock = &clock, .log = [this](const std::string& s) { log.push_back(s); std::printf("  log: %s\n", s.c_str()); }}};
    System system;
    Kernel& k = system.kernel();
    X86Context& ctx = bridge.processor().current().ctx;     // of the thread that stands for "none"

    explicit Console(SystemConfig config = {}) : system(bridge, std::move(config)) {}
    Console(const Console&) = delete;

    uint32_t memory(uint32_t bytes) { return k.allocate(bytes); }
    uint32_t& word(uint32_t address) { return *k.ptr<uint32_t>(address); }
    uint8_t& byte(uint32_t address) { return *k.ptr<uint8_t>(address); }
    uint32_t string(std::string_view text) {                // of C
        const uint32_t at = k.allocate(uint32_t(text.size()) + 1);
        std::memcpy(k.ptr<char>(at), text.data(), text.size());
        return at;
    }
    uint32_t ansi(std::string_view text) {
        const uint32_t at = k.allocate(sizeof(AnsiString));
        *k.ptr<AnsiString>(at) = {uint16_t(text.size()), uint16_t(text.size() + 1), string(text)};
        return at;
    }
    uint32_t variable(std::string_view name) { return bridge.exports().address(loader::ordinal_of(name)); }
    bool said(std::string_view text) const { for (const std::string& s : log) if (s.find(text) != std::string::npos) return true; return false; }

    uint32_t call(std::string_view name, std::initializer_list<uint32_t> arguments = {}) { return call(ctx, name, arguments); }
    // On the stack of a thread. The words of a fastcall function begin with those in ecx and edx.
    uint32_t call(X86Context& c, std::string_view name, std::initializer_list<uint32_t> arguments = {}) {
        const loader::KernelExport* e = loader::find_export(loader::ordinal_of(name));
        CHECK(e && e->kind != loader::ExportKind::Data && bridge.exports().provided(e->ordinal));
        if (!e) return 0;
        const uint32_t esp = c.esp.u32, *a = arguments.begin();
        size_t count = arguments.size();
        if (e->kind != loader::ExportKind::Cdecl) CHECK_EQ(count * 4, size_t(e->argument_bytes));
        if (e->kind == loader::ExportKind::Fastcall) {
            if (count) { c.ecx.u32 = *a++; --count; }
            if (count) { c.edx.u32 = *a++; --count; }
        }
        for (size_t n = count; n-- > 0;) x86::x86_push32(c, c.base, a[n]);
        x86::x86_push32(c, c.base, kBack);
        x86::x86_call(c, c.base, bridge.exports().address(e->ordinal));
        if (e->kind == loader::ExportKind::Cdecl) c.esp.u32 += uint32_t(count) * 4;
        CHECK_EQ(c.esp.u32, esp);
        return c.eax.u32;
    }
    uint64_t wide() const { return uint64_t(ctx.edx.u32) << 32 | ctx.eax.u32; }                // the result of a function that gives 64 bits
};

// The console that a routine of the test finds when the console calls it.
inline Console* t_console = nullptr;
struct Running : Console {
    explicit Running(SystemConfig config = {}) : Console(std::move(config)) { t_console = this; }
    ~Running() { t_console = nullptr; }
    template <auto Function> uint32_t routine(const char* name = "a routine of the test") { return bridge.exports().callback(&x86::host_function<Function>, name); }
    // Runs a function(X86Context&, uint32_t) as the title's first thread. The code the run ended with, or -1 and `fault`.
    std::string fault;
    template <auto Function> int run() {
        try { return bridge.run_from(routine<Function>()); } catch (const std::exception& e) { fault = e.what(); std::printf("  fault: %s\n", e.what()); return -1; }
    }
};

}  // namespace core_test
