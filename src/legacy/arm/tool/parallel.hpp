// The same work for many things at once, on every processor of the machine. The order in which they are done is nobody's business: what they make goes into places that
// were there before.
#pragma once
#include <cstddef>
#include <functional>

namespace nue::legacy::arm::tool {

void in_parallel(size_t count, const std::function<void(size_t)>& one);         // one(0) to one(count - 1), each once. Comes back when all are done

}  // namespace nue::legacy::arm::tool
