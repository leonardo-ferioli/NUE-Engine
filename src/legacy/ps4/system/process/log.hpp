#pragma once
#include <string>

namespace nue::legacy::ps4::system::process {

void log_once(const std::string& what);                                    // a warning the first time, nothing after that

}  // namespace nue::legacy::ps4::system::process
