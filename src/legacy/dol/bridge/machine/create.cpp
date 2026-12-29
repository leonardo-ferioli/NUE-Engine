// The machine as it is before the first instruction of a program. What the console's start leaves in memory is written by the loaders of each console.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

#include <algorithm>

namespace nue::legacy::dol {

std::unique_ptr<Guest> Guest::create(const GuestDesc& desc, std::string* error) {
    using namespace bridge;
    const auto fail = [&](const char* why) { if (error) *error = why; return std::unique_ptr<Guest>(); };
    constexpr uint32_t kMost = 128u << 20, kPage = 65536;
    if (desc.memory1 == 0 || desc.memory1 > kMost || desc.memory1 % kPage) return fail("the main memory must be a multiple of 64 KiB, and at most 128 MiB");
    if (desc.wii && (desc.memory2 > kMost || desc.memory2 % kPage)) return fail("the second memory must be a multiple of 64 KiB, and at most 128 MiB");
    if (desc.bus_clock < 4000 || desc.bus_clock > 4000000000) return fail("the bus clock is out of range");

    ArenaConfig config;                                         // what host code allocates for the guest lies where the console has nothing
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x70000000;
    nue_result result = NUE_OK;
    std::unique_ptr<ArenaMemory> arena = ArenaMemory::create(config, &result);
    if (!arena) return fail("this host has no 4 GiB of address space for the guest");
    if (NUE_FAILED(arena->commit(kMemory1, desc.memory1, kPageReadWrite)) || NUE_FAILED(arena->commit(kLockedCache, kLockedCacheBytes, kPageReadWrite)) ||
        (desc.wii && desc.memory2 && NUE_FAILED(arena->commit(kMemory2, desc.memory2, kPageReadWrite)))) return fail("this host has no memory for the guest");
    return std::make_unique<GuestImpl>(desc, std::move(arena));
}

Guest& guest_of(ppc::PPCContext750& ctx) { return bridge::GuestImpl::of(ctx); }

}  // namespace nue::legacy::dol

namespace nue::legacy::dol::bridge {
namespace {

std::unique_ptr<GuestClock> make_clock(const GuestDesc& desc) {
    const uint64_t rate = desc.bus_clock / 4;
    if (desc.real_time) return std::make_unique<RealClock>(rate);
    // The processor runs at three times the bus clock, so a tick is twelve of its cycles: a short loop with its load, compare and branch takes about half a tick.
    return std::make_unique<SteppedClock>(rate, std::max(1u, desc.loop_budget / 2));
}

}  // namespace

GuestImpl::GuestImpl(const GuestDesc& desc, std::unique_ptr<ArenaMemory> arena)
    : desc_(desc), arena_(std::move(arena)), base_(arena_->base()), functions_(ppc::ppc_miss(static_cast<const ppc::PPCContext750*>(nullptr))),
      thread_(std::this_thread::get_id()), ram_(base_, desc.memory1, desc.wii ? desc.memory2 : 0), clock_(make_clock(desc)), lines_(*this) {
    desc_.loop_budget = std::clamp(desc.loop_budget, 1u, 0x40000000u);
    set_hooks(hooks_);
    ppc::ppc_clear(ctx_, functions_, hooks_);
    ctx_.host = this;
    ctx_.pipe = &pipe_;
    ctx_.msr = kMsrAtStart;
    ctx_.hid2 = 0xE0000000;                                     // quantized loads and stores, the write-gather pipe, paired singles
    ctx_.r1.u64 = std::min(0x816FFFF0u, kMemory1 + desc.memory1 - 16);     // a program sets its own stack at once
    ctx_.downcount = int32_t(desc_.loop_budget);

    spr_[kPvr] = desc.wii ? 0x00087102 : 0x00083214;
    spr_[kHid0] = desc.wii ? 0x0011C264 : 0x0011C064;           // caches on, dynamic power management
    spr_[kHid1] = 0x80000000;
    spr_[kHid4] = desc.wii ? 0x83900000 : 0;
    spr_[kWpar] = 0x0C008000;
    const auto map = [&](uint32_t upper, uint32_t from, uint32_t to) { spr_[upper] = from; spr_[upper + 1] = to; };
    map(kIbat0u, 0x80001FFF, 0x00000002);
    map(kIbat0u + 8, 0x80001FFF, 0x00000002);                   // DBAT0
    map(kIbat0u + 10, 0xC0001FFF, 0x0000002A);                  // DBAT1: without a cache
    if (desc.wii) {
        map(kIbat4u, 0x90001FFF, 0x10000002);
        map(kIbat4u + 8, 0x90001FFF, 0x10000002);
        map(kIbat4u + 10, 0xD0001FFF, 0x1000002A);
    }
}

}  // namespace nue::legacy::dol::bridge
