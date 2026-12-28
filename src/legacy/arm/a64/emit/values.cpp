// What registers are known to hold, and which bytes of the image are as good as numbers. `adrp x8, page` with `ldr x0, [x8, #offset]` some lines later becomes a load
// from one address that the compiler sees; a load of a constant from .rodata becomes the constant.
#include "a64/emit/writer.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64 {

Facts::Facts(const Program& program) {
    for (const Pointer& p : program.pointers) words_.push_back(p.at);
    for (const Import& i : program.imports) words_.push_back(i.slot);
    std::sort(words_.begin(), words_.end());
}
bool Facts::fixed(const Image& image, int64_t place, uint32_t bytes) const {
    if (place < 0 || !image.constant(uint64_t(place), bytes)) return false;
    const uint64_t from = uint64_t(place);
    const auto it = std::lower_bound(words_.begin(), words_.end(), from < 7 ? 0 : from - 7);    // the first word that ends behind `from`
    return it == words_.end() || *it >= from + bytes;
}

void Writer::set_sp(bool wide, uint32_t n, const Known& value) {
    if (value.kind == Known::Place) {
        set_sp(wide, n, image_address(int64_t(value.value)));
        if (wide) known[n] = value;                                                              // half an address is not known: the loader decides where the image goes
    } else {
        const uint64_t v = wide ? value.value : value.value & 0xFFFFFFFF;
        set_sp(true, n, fmt::format("0x{:X}ull", v));
        known[n] = {Known::Number, v};
    }
}

void Writer::forget_named() {
    for (size_t at = text.find("c.x["); at != std::string::npos; at = text.find("c.x[", at + 1)) {
        uint32_t n = 0;
        size_t p = at + 4;
        for (; p < text.size() && text[p] >= '0' && text[p] <= '9'; ++p) n = n * 10 + uint32_t(text[p] - '0');
        if (p == at + 4 || n > 31) { forget(); return; }                                         // an index that is not a number: any of them
        known[n] = {};
    }
}

Known Writer::sum(const Known& a, const Known& b, bool minus) {
    if (a.kind == Known::Nothing || b.kind == Known::Nothing) return {};
    if (a.kind == Known::Place && b.kind == Known::Place) return minus ? Known{Known::Number, a.value - b.value} : Known{};
    if (b.kind == Known::Place && minus) return {};
    return {a.kind == Known::Place || b.kind == Known::Place ? Known::Place : Known::Number, minus ? a.value - b.value : a.value + b.value};
}

Address Writer::address(uint32_t base, int64_t offset) const {
    if (known[base].kind == Known::Place) return address_of(int64_t(known[base].value + uint64_t(offset)));
    if (!offset) return {fmt::format("c.x[{}]", base)};
    return {fmt::format("c.x[{}] {} {}", base, offset < 0 ? "-" : "+", offset < 0 ? -offset : offset)};
}

bool Writer::constant(const Address& a, uint32_t bytes, uint64_t (&out)[2]) const {
    if (!facts || a.place == kNoTarget || !facts->fixed(image, a.place, bytes)) return false;
    out[0] = image.read(uint64_t(a.place), std::min(bytes, 8u));
    out[1] = bytes == 16 ? image.read(uint64_t(a.place) + 8, 8) : 0;
    return true;
}

}  // namespace nue::legacy::arm::tool::a64
