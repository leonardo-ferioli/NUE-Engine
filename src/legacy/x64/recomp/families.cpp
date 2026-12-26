// Fills the registry with every family (families.h).
#include "families.h"

namespace nue::x64recomp {

void register_all_families() {
    static bool done = false;
    if (done) return;
    done = true;
    register_integer(registry());
    register_bits(registry());
    register_control(registry());
    register_string(registry());
    register_atomic(registry());
    register_sse_scalar(registry());
    register_sse_packed(registry());
    register_avx(registry());
    register_x87(registry());
    register_mmx(registry());
    register_system(registry());
}

}  // namespace nue::x64recomp
