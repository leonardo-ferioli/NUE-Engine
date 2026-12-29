// What the texts of both kinds of programs share.
#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace nue::legacy::ps3::rsx::shaders {

inline std::string swizzle_text(const std::array<uint8_t, 4>& s) {
    if (s == std::array<uint8_t, 4>{0, 1, 2, 3}) return "";
    std::string t = ".";
    for (uint32_t i = 0; i < 4; ++i) t += "xyzw"[s[i] & 3];
    return s[0] == s[1] && s[0] == s[2] && s[0] == s[3] ? t.substr(0, 2) : t;
}
inline std::string mask_text(uint32_t mask) {
    if ((mask & 15) == 15) return "";
    std::string t = ".";
    for (uint32_t i = 0; i < 4; ++i) if (mask >> i & 1) t += "xyzw"[i];
    return t;                                         // a lone dot: nothing is written
}
inline std::string condition_text(uint32_t condition, uint32_t reg, const std::array<uint8_t, 4>& swizzle) {
    static constexpr const char* kNames[8] = {"FL", "LT", "EQ", "LE", "GT", "NE", "GE", "TR"};
    return std::string("(") + kNames[condition & 7] + std::to_string(reg) + swizzle_text(swizzle) + ")";
}

}  // namespace nue::legacy::ps3::rsx::shaders
