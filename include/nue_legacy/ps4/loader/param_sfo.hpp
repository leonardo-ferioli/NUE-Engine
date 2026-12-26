// param.sfo: what the console knows of a title (its id, version, and numbers the title reads back through sceAppContent and sceSystemService).
#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <string>

namespace nue::legacy::ps4::loader {

struct ParamSfo {
    std::map<std::string, std::string> texts;            // "TITLE_ID" -> "CUSA00000"
    std::map<std::string, uint32_t> numbers;             // "USER_DEFINED_PARAM_1"
    std::string text(const std::string& key, const std::string& otherwise = "") const { const auto i = texts.find(key); return i == texts.end() ? otherwise : i->second; }
    uint32_t number(const std::string& key, uint32_t otherwise = 0) const { const auto i = numbers.find(key); return i == numbers.end() ? otherwise : i->second; }
};
bool parse_param_sfo(std::span<const uint8_t> file, ParamSfo& out, std::string& error);

}  // namespace nue::legacy::ps4::loader
