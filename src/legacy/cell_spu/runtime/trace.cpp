#include "runtime/trace.hpp"
#include "decode/spu_isa.hpp"
#include "nue/core.h"
#include "runtime/word.hpp"

#include <atomic>
#include <cstdlib>

namespace nue::legacy::cell_spu {
namespace {
const char* name(const Place& place) { return place.image->image().name ? place.image->image().name : "?"; }
}  // namespace

bool trace() {
    static const bool on = [] { const char* v = std::getenv("NUE_SPU_TRACE"); return v && *v && *v != '0'; }();
    return on;
}

void trace_image(const Place& place) {
    if (!trace() || !place.image->first_time()) return;
    NUE_LOGI("cell_spu", "\"%s\" runs, recompiled: 0x%05X to 0x%05X%s, %u functions, hash 0x%016llX", name(place), unsigned(place.start), unsigned(place.start + place.image->size()),
             place.image->image().relocatable ? " (relocatable)" : "", unsigned(place.image->image().function_count), static_cast<unsigned long long>(place.image->image().hash));
}

void trace_missed(const uint8_t* ls, uint32_t pc, const Extent& extent, uint64_t hash, const Place& known) {
    static std::atomic<bool> said{false};
    const auto number = static_cast<unsigned long long>(hash);
    if (trace()) {
        NUE_LOGI("cell_spu", "interpreted: 0x%05X to 0x%05X, hash 0x%016llX, entered at 0x%05X with \"%s\"%s%s%s", unsigned(extent.address), unsigned(extent.address + extent.bytes), number,
                 unsigned(pc), isa::text(isa::decode(word_at(ls, pc)), pc).c_str(), known ? "; \"" : "", known ? name(known) : "", known ? "\" has no function there" : "");
    } else if (!said.exchange(true)) {
        NUE_LOGI("cell_spu", "a program runs without a translation (0x%05X to 0x%05X, hash 0x%016llX): it is interpreted. NUE_SPU_TRACE=1 in the environment names all of them",
                 unsigned(extent.address), unsigned(extent.address + extent.bytes), number);
    }
}

}  // namespace nue::legacy::cell_spu
