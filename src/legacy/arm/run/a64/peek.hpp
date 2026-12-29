// Memory that may not be there, read without a fault: for texts about a guest that went wrong.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::arm::a64_run {

class Peek {
public:
    Peek();
    ~Peek();
    Peek(const Peek&) = delete;
    Peek& operator=(const Peek&) = delete;
    bool read(uint64_t address, void* to, size_t bytes) const;              // at most 512. False: not all of it can be read, and `to` is as it was
private:
    [[maybe_unused]] int pipe_[2] = {-1, -1};
};

}  // namespace nue::legacy::arm::a64_run
