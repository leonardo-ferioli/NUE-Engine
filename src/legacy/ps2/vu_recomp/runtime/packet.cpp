// Packets of XGKICK, and the registers behind a window that leads nowhere.
#include "nue/core.h"
#include "nue_legacy/ps2/vu/timing.hpp"
#include "nue_legacy/ps2/vu_recomp/code.hpp"

#include <atomic>

namespace nue::legacy::ps2::vu_recomp {

VuRegisters& nobody() {
    thread_local VuRegisters registers = [] {
        VuRegisters r;
        r.vf[0].f32[3] = 1.0f;
        return r;
    }();
    return registers;
}

uint64_t begin_packet(VectorUnit& unit, DataMemory memory, uint32_t quadword, uint64_t begin) {
    const uint32_t length = vu::packet_quadwords(memory, quadword);
    static std::atomic<bool> missed = false;
    if (unit.kick) unit.kick(quadword);
    else if (!missed.exchange(true)) nue_log_write(NUE_LOG_WARN, "ps2.vu_recomp", nullptr, 0, "unit %u: XGKICK at quadword %03X, and nobody takes graphics packets (VectorUnit::kick)", unit.number(), quadword);
    return begin + uint64_t(vu::kQuadwordCycles) * length;
}

}  // namespace nue::legacy::ps2::vu_recomp
