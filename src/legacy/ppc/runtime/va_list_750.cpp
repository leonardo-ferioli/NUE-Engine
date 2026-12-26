#include "nue_legacy/ppc/abi_750.hpp"

namespace nue::legacy::ppc {

uint32_t VaList750::word() {
    if (list_->gpr < 8) return from_be<uint32_t>(base_ + list_->registers.get() + 4u * list_->gpr++);
    const uint32_t at = list_->overflow;
    list_->overflow = at + 4;
    return from_be<uint32_t>(base_ + at);
}
uint64_t VaList750::doubleword() {
    if (list_->gpr < 8) list_->gpr = uint8_t((list_->gpr + 1) & ~1);       // the pair starts at r3, r5, r7 or r9
    if (list_->gpr < 8) {
        const uint64_t v = from_be<uint64_t>(base_ + list_->registers.get() + 4u * list_->gpr);
        list_->gpr = uint8_t(list_->gpr + 2);
        return v;
    }
    const uint32_t at = (list_->overflow.get() + 7) & ~7u;
    list_->overflow = at + 8;
    return from_be<uint64_t>(base_ + at);
}
double VaList750::real() {
    if (list_->fpr < 8) return from_be<double>(base_ + list_->registers.get() + 32 + 8u * list_->fpr++);
    const uint32_t at = (list_->overflow.get() + 7) & ~7u;
    list_->overflow = at + 8;
    return from_be<double>(base_ + at);
}

}  // namespace nue::legacy::ppc
