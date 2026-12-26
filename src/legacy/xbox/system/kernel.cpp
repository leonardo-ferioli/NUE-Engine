#include "kernel.hpp"

#include "nue/core.h"

namespace nue::legacy::xbox::system {

Kernel::Kernel(Bridge& b, SystemConfig c) : bridge(b), config(std::move(c)), objects(*this), dispatcher(*this), virtual_memory(*this) {
    bridge.kernel = this;
    // 1601 to 1970 in seconds, then in units of 100 ns. A stepped clock starts at a fixed date, so that a test's run is the same every time.
    const uint64_t unix_ms = bridge.clock().stepped() ? 1'000'000'000'000ull : uint64_t(nue_time_unix_ms());
    system_time_at_start = (11'644'473'600'000ull + unix_ms) * 10'000 - interrupt_time();
    for (const ObjectType t : {ObjectType::Event, ObjectType::Mutant, ObjectType::Semaphore, ObjectType::Timer, ObjectType::IoCompletion, ObjectType::Device, ObjectType::File, ObjectType::Directory,
                               ObjectType::SymbolicLink, ObjectType::Thread}) add_variable(uint32_t(t), 28);        // OBJECT_TYPE: the game compares addresses
    for (const auto add : {add_ob, add_dbg, add_hal, add_ex, add_xe, add_av, add_mm, add_ke, add_ps, add_io, add_rtl, add_seh, add_xc}) add(*this);
}
Kernel::~Kernel() { bridge.kernel = nullptr; }

uint32_t Kernel::add_variable(uint32_t ordinal, uint32_t bytes) {
    const uint32_t address = allocate(bytes);
    bridge.exports().provide_data(ordinal, address);
    return address;
}

System::System(Bridge& bridge, SystemConfig config) : kernel_(std::make_unique<Kernel>(bridge, std::move(config))) {}
System::~System() = default;

}  // namespace nue::legacy::xbox::system
