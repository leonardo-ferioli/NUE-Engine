// The errno of the title's threads. libkernel has the variable and gives its address (__error); every C library and every part of the layer uses this one, through Services.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system::process {

int32_t* error_address();                                                   // of the running thread; it stays the same for as long as the thread lives
int32_t get_errno();
void set_errno(int32_t value);

}  // namespace nue::legacy::ps4::system::process
