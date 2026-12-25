// Modules as the title names them: loaded images and the layer's own libraries.
#pragma once
#include <cstdint>
#include <vector>

namespace nue::legacy::xone {

uint64_t find_module(const char* name);                     // with or without folder and extension; 0 when there is none
uint64_t main_module();
bool is_module(uint64_t module);
uint64_t module_export(uint64_t module, const char* name, uint16_t ordinal);      // 0 when it has none
std::vector<uint64_t> exports_of_title(const char* name);     // of every loaded image that has it
void disable_thread_calls(uint64_t module);

}  // namespace nue::legacy::xone
