// The class that the rest of NUE sees. What it does is in Processor (processor.hpp).
#include "processor.hpp"

namespace nue::legacy::m68k {

struct M68000::Impl {
    explicit Impl(Bus& bus) : processor(bus) {}
    Processor processor;
};

M68000::M68000(Bus& bus) : impl_(std::make_unique<Impl>(bus)) {}
M68000::~M68000() = default;
void M68000::reset() { impl_->processor.reset(); }
int M68000::run(int clocks) { return impl_->processor.run(clocks); }
void M68000::end_run() { impl_->processor.end_run(); }
int M68000::clocks() const { return impl_->processor.clocks(); }
void M68000::set_interrupt(unsigned level) { impl_->processor.set_interrupt(level); }
State M68000::state() const { return impl_->processor.state(); }
Registers M68000::registers() const { return impl_->processor.registers(); }
void M68000::set_registers(const Registers& registers) { impl_->processor.set_registers(registers); }

}  // namespace nue::legacy::m68k
