// The console's own modules, which this layer stands for: they have no file and no code, and all the same a title loads them, gets a handle and asks for their functions by name.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::ps4::system::process {

inline constexpr int32_t kLibkernel = 0x2001;                               // its handle on every console; programs have it as a constant

// The handle of the module with this file name ("libSceFiber", "libSceFiber.sprx", a whole path); 0: the layer does not stand for it. The first call for a name gives it its handle.
int32_t system_module(std::string_view name);
std::string system_module_name(int32_t handle);                             // "libSceFiber.sprx"; empty: nobody has that handle
std::vector<int32_t> system_modules();                                      // those that have been asked for, and libkernel

// A function of one of them, or a variable; 0: this layer has no such name there.
uint64_t system_symbol(int32_t handle, std::string_view name);

}  // namespace nue::legacy::ps4::system::process
