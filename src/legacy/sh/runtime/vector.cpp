// `fipr`, `ftrv`, `fsrra` and `fsca` over the integer model of the chip. See nue_legacy/sh/ops/vector.hpp.
#include "nue_legacy/sh/ops/vector.hpp"

#include "third_party/sh4fpu/emu.h"
#include "third_party/sh4fpu/sh4fpu.h"

namespace nue::legacy::sh::ops::vector {
namespace {

bool towards_zero(uint32_t fpscr) { return (fpscr & kFpscrRound) == 1; }
bool small_is_zero(uint32_t fpscr) { return (fpscr & kFpscrDn) != 0; }

struct Sines {
    uint32_t of[65536];
    explicit Sines(bool zero) { for (uint32_t angle = 0; angle < 65536; ++angle) of[angle] = sh4fpu::fsca_round(sh4fpu::fsca(angle), zero); }
};

}  // namespace

// The model says which exceptions an instruction raises. Nothing keeps them (fpu.hpp).
uint32_t inner_product(const uint32_t* m, const uint32_t* n, uint32_t fpscr) {
    uint32_t cause = 0;
    return sh4fpu::fipr(m, n, towards_zero(fpscr), small_is_zero(fpscr), cause);
}

void transform(const uint32_t* matrix, uint32_t* v, uint32_t fpscr) { sh4fpu::ftrv(matrix, v, towards_zero(fpscr), small_is_zero(fpscr)); }

uint32_t inverse_root(uint32_t x, uint32_t fpscr) {
    uint32_t cause = 0;
    return sh4fpu::fsrra(x, towards_zero(fpscr), small_is_zero(fpscr), cause);
}

const uint32_t* sines(uint32_t fpscr) {
    if (towards_zero(fpscr)) {
        static const Sines cut(true);
        return cut.of;
    }
    static const Sines nearest(false);
    return nearest.of;
}

}  // namespace nue::legacy::sh::ops::vector
