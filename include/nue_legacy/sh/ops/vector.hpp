// The four instructions of the SH-4 whose results are not what IEEE arithmetic gives: `fipr` (inner product), `ftrv` (matrix by vector), `fsca` (sine and cosine), `fsrra` (one over the square root). Not
// written yet: the package of the FPU group fills it, over the model of the chip in src/legacy/sh/third_party/sh4fpu, with a fast form beside the exact one (research/cpu_sh.md, section 6).
#pragma once

#include "nue_legacy/sh/context.hpp"

namespace nue::legacy::sh::ops::vector {}
