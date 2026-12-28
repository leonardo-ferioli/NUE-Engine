// The machine of the pipeline tests (mips/pipeline_machine.hpp) with the interpreter in it, in the three ways that a bridge may have it. The checks of pipeline_checks.hpp run on `m` and do not notice.
#pragma once

#include "mips/asm/assembler.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"
#include "run.hpp"

#include <memory>

namespace nue::legacy::mips::test {

enum class Way {
    interpreted,                                                         // it knows of no translated code
    run,                                                                 // it does Host::run, and calls the functions of the table
    fallback                                                             // the table does Host::run, and Host::missing asks the interpreter
};

template <class Env> class MixedMachine final : public Host<typename Env::Context> {
public:
    using Context = typename Env::Context;
    using Memory = typename Env::Memory;

    MixedMachine(const std::string& file, const CodeModule<Context>& module, Way way, InterpreterOptions options = {})
        : m(file, module), interpreter(way == Way::interpreted ? nullptr : &m.table, std::move(options)), way_(way) { m.ctx.host = this; }

    PipelineMachine<Env> m;
    Interpreter<Context, Memory> interpreter;
    unsigned fallbacks = 0;                                              // that found code to interpret

    // Every second function that is in memory loses its translation, beginning with the first or the second one.
    void forget(uint32_t first) {
        for (const auto& p : m.table.placed()) for (uint32_t k = first; k < p.section->entry_count; k += 2) m.table.set(p.address + p.section->entries[k].offset, nullptr);
    }
    // Code that arrives while the program runs: nobody has translated it.
    void put(Assembler& a) {
        const uint32_t at = a.begin();
        const std::vector<uint8_t> bytes = a.finish();
        std::memcpy(m.base() + Memory::fold(at), bytes.data(), bytes.size());
    }

    void run(Context& c, uint8_t* b, uint32_t until) override {
        if (way_ == Way::fallback) m.table.run(c, b, until);
        else interpreter.run(c, b, until);
    }
    void missing(Context& c, uint8_t* b) override {
        if (way_ != Way::interpreted && m.table.enter(c, b)) return;
        if (interpreter.fallback(c, b)) { ++fallbacks; return; }
        m.missing(c, b);
    }
    void checkpoint(Context& c, uint8_t* b) override { m.checkpoint(c, b); }
    void syscall(Context& c, uint8_t* b, uint32_t pc, uint32_t code) override { m.syscall(c, b, pc, code); }
    void breakpoint(Context& c, uint8_t* b, uint32_t pc, uint32_t code) override { m.breakpoint(c, b, pc, code); }
    void trap(Context& c, uint8_t* b, uint32_t pc) override { m.trap(c, b, pc); }
    void overflow(Context& c, uint8_t* b, uint32_t pc) override { m.overflow(c, b, pc); }
    uint64_t cop0_read(Context& c, unsigned reg) override { return m.cop0_read(c, reg); }
    void cop0_write(Context& c, unsigned reg, uint64_t value) override { m.cop0_write(c, reg, value); }
    void cop0(Context& c, uint8_t* b, uint32_t pc, uint32_t word) override { m.cop0(c, b, pc, word); }
    uint64_t cop2(Context& c, uint8_t* b, uint32_t pc, typename Host<Context>::Cop2 what, uint32_t reg, uint64_t value) override { return m.cop2(c, b, pc, what, reg, value); }
    uint64_t device_read(Context& c, uint32_t address, unsigned bytes) override { return m.device_read(c, address, bytes); }
    void device_write(Context& c, uint32_t address, uint64_t value, unsigned bytes) override { m.device_write(c, address, value, bytes); }
    void unimplemented(Context& c, uint32_t pc, const char* what) override { m.unimplemented(c, pc, what); }

private:
    const Way way_;
};

// The checks on a program that is interpreted from end to end, and on programs of which every second function is translated, in both ways that they can be mixed. make(way) gives a machine, checks(machine) uses it.
template <class Make, class Checks> void every_way(Make&& make, Checks&& checks) {
    {
        auto x = make(Way::interpreted);
        checks(x->m);
    }
    unsigned fallbacks = 0;                                              // of both halves: a check that calls one function needs the interpreter for one of them
    for (const Way way : {Way::run, Way::fallback}) for (const uint32_t first : {0u, 1u}) {
        auto x = make(way);
        x->forget(first);
        checks(x->m);
        fallbacks += x->fallbacks;
    }
    CHECK(fallbacks > 0);
    auto x = make(Way::fallback);                                        // nothing is translated, and all of it goes through Host::missing
    x->forget(0);
    x->forget(1);
    checks(x->m);
    CHECK(x->fallbacks > 0);
}

}  // namespace nue::legacy::mips::test
