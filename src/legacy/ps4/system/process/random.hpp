#pragma once
#include <cstddef>

namespace nue::legacy::ps4::system::process {

// Numbers nobody can guess: ChaCha20 with a key from the host's own source, and a new one after every megabyte. Any thread.
void random_bytes(void* to, size_t bytes);

}  // namespace nue::legacy::ps4::system::process
