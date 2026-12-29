#include "device/unknowns.hpp"

#include <cstdio>

namespace nue::legacy::xbox::gfx {

bool Unknowns::first(uint64_t key) {
    std::lock_guard<std::mutex> lock(m_);
    return ++counts_[key] == 1;
}

void Unknowns::method(uint32_t klass, uint32_t method) {
    if (!first(uint64_t(1) << 60 | uint64_t(klass) << 32 | method)) return;
    char text[96];
    std::snprintf(text, sizeof text, "xbox gfx: class %02X method %04X is not known", unsigned(klass), unsigned(method));
    host_.log(text);
}

void Unknowns::access(uint32_t offset, bool write, uint32_t value) {
    if (!first(uint64_t(write ? 2 : 3) << 60 | offset)) return;
    char text[96];
    if (write) std::snprintf(text, sizeof text, "xbox gfx: register %06X is not known (written: %08X)", unsigned(offset), unsigned(value));
    else std::snprintf(text, sizeof text, "xbox gfx: register %06X is not known (read)", unsigned(offset));
    host_.log(text);
}

void Unknowns::once(const std::string& text) {
    {
        std::lock_guard<std::mutex> lock(m_);
        if (++texts_[text] != 1) return;
    }
    host_.log("xbox gfx: " + text);
}

uint64_t Unknowns::count() const {
    std::lock_guard<std::mutex> lock(m_);
    uint64_t sum = 0;
    for (const auto& [key, n] : counts_) sum += n;
    for (const auto& [text, n] : texts_) sum += n;
    return sum;
}

}  // namespace nue::legacy::xbox::gfx
