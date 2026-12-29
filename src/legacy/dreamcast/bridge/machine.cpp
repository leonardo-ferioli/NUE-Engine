// How the machine is made, and the state in which a program finds it.
#include "nue_legacy/dreamcast/bridge/machine.hpp"

#include "code_watch.hpp"
#include "nue/core.h"
#include "reports.hpp"

namespace nue::legacy::dreamcast {

namespace {
// The processor keeps this range for itself and has nothing in it: what the arena hands out there can be taken for nothing else.
constexpr uint32_t kSpareBegin = 0xE4000000u, kSpareEnd = 0xF0000000u;
}  // namespace

Machine::Machine()
    : catalogue_(functions_, [this](uint32_t address, uint32_t bytes) -> const uint8_t* { return memory(address, bytes); }), reports_(std::make_unique<bridge::Reports>()),
      watch_(std::make_unique<bridge::CodeWatch>(functions_, catalogue_, clock_, [this](uint32_t address, uint32_t bytes) -> const uint8_t* { return memory(address, bytes); })) {
    services_[kMachine] = this;
    clock_.follow(&context_.cycles, &context_.yield_at);
    devices_.unclaimed = onchip_.unclaimed = [this](uint32_t address, uint64_t value, unsigned bytes, bool write) { unclaimed(address, value, bytes, write); };
    start();
}
Machine::~Machine() = default;

std::unique_ptr<Machine> Machine::create(std::string* error) {
    ArenaConfig config;                                            // all 4 GiB, so that no address of the guest is outside
    config.alloc_begin = kSpareBegin;
    config.alloc_end = kSpareEnd;
    nue_result result = NUE_OK;
    std::unique_ptr<Machine> machine(new Machine);
    machine->memory_ = ArenaMemory::create(config, &result);
    if (machine->memory_) result = machine->memory_->commit(kRam, kRamBytes, kPageReadWrite);
    if (machine->memory_ && !NUE_FAILED(result)) return machine;
    if (error) {
        const char* why = nue_get_last_error_message();
        *error = machine->memory_ ? "the Dreamcast's 16 MiB of memory were refused" : "4 GiB of address space for the Dreamcast were refused";
        if (why && *why) *error += std::string(": ") + why;
    }
    return nullptr;
}

void Machine::add_code(const sh::CodeModule& module) {
    if (module.version != sh::kCodeModuleVersion)
        sh::fatal("dreamcast: the code of %s was written by another version of nue_sh_recomp (%u, and this program was built with %u): translate it again", module.name, module.version, sh::kCodeModuleVersion);
    if (module.profile != sh::Profile::sh4) sh::fatal("dreamcast: the code of %s is for another processor (%s)", module.name, sh::profile_name(module.profile));
    catalogue_.add(module);
}

void Machine::set_look_interval(uint64_t cycles) { watch_->interval = cycles; }
void Machine::set_report_limit(unsigned count) { reports_->unclaimed.limit(count); }

void Machine::start(uint32_t pc) {
    Context& ctx = context_;
    const uint64_t cycles = ctx.cycles;
    const uint32_t nesting = ctx.nesting;                          // the frames are there still, when a host function starts the program
    ctx = Context{};
    ctx.cycles = cycles;
    ctx.nesting = nesting;
    ctx.host = this;
    ctx.services = services_;
    functions_.attach(ctx);
    ctx.pc = pc;
    ctx.pr = sh::kHostReturn;                                      // a program that returns from its first function is over (run_until)
    ctx.r[15] = kStackTop;
    // The start-up code of the disc has set these ...
    ctx.vbr = 0x8C00F400u;
    sh::ops::status::write_sr<sh::Profile::sh4>(ctx, sh::kSrMd | sh::kSrBl | sh::kSrMask);
    // ... and these are as the boot ROM left them. The field, and not write_fpscr: whoever goes into the guest's code sets the host's mode by it.
    ctx.fpscr = kFpscrAtStart;
    ctx.gbr = 0x8C000000u;
    ctx.ssr = 0x40000001u;
    ctx.spc = 0x8C000776u;
    ctx.sgr = kStackTop;
    ctx.dbr = 0x8C000010u;
    cache_control(0);
    queue_area_[0] = queue_area_[1] = 0x10000000u;
    stopped_ = false;
    wait_ = Wait::none;
}

void Machine::raise(unsigned line) {
    if (!interrupts_) {
        if (reports_->lines.first(line)) nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "line %u was raised, and there is no interrupt controller (Machine::set_interrupts)", line);
        return;
    }
    interrupts_->raise(line);
    clock_.attention();
}
void Machine::lower(unsigned line) { if (interrupts_) interrupts_->lower(line); }

}  // namespace nue::legacy::dreamcast
