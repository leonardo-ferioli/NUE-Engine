// What reading and writing have in common, in one piece of memory or in many.
#pragma once
#include "io/requests.hpp"

namespace nue::legacy::xbox::system::io {

struct Caller { uint32_t file = 0, event = 0, apc = 0, context = 0, status_block = 0; };        // the first five arguments of all of these calls
NtStatus transfer(Kernel& k, bool write, const Caller& c, std::vector<Piece> pieces, uint32_t bytes, const int64_t* offset);

}  // namespace nue::legacy::xbox::system::io
