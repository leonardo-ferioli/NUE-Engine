// FloatMode: the state of ops/host_mode.h for as long as the guard lives, and no exceptions: a host that lets the processor report its own divisions by zero does not want those of
// an SPU program, which are results like others.
#include "nue_legacy/cell_spu/ops/host_mode.h"
#include "nue_legacy/cell_spu/runtime.hpp"

namespace nue::legacy::cell_spu {
namespace {
#if defined(__x86_64__) || defined(_M_X64)
constexpr uint32_t kSet = kSpuHostMode | 0x1F80, kClear = 0;            // the six masks of MXCSR
#else
constexpr uint32_t kSet = kSpuHostMode, kClear = 0x9F00;                // the trap enables of FPCR
#endif
}  // namespace

FloatMode::FloatMode() : saved_(spu_host_mode()) { spu_host_mode_set((saved_ & ~kClear) | kSet); }
FloatMode::~FloatMode() { spu_host_mode_leave(saved_); }

}  // namespace nue::legacy::cell_spu
