// What lies in /dev, and the console that descriptors 0 to 2 lead to.
#pragma once
#include "files/file.hpp"

#include <functional>
#include <string>

namespace nue::legacy::ps4::system::files {

bool is_device(const std::string& guest);                                // "/dev/null"
void for_each_device(const std::function<void(const char* name)>& name);
Opened open_device(const std::string& guest, int32_t flags);
FileRef open_console();                                                  // whole lines go to NUE's log; there is nothing to read

void random_bytes(void* to, uint64_t bytes);                             // of this machine

}  // namespace nue::legacy::ps4::system::files
