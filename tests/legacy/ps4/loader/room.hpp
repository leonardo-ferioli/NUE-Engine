// Memory with nothing readable on either side of it: whoever goes one byte outside stops the test.
#pragma once
#include "nue/vm.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>

class Room {
public:
    explicit Room(uint64_t bytes) : bytes_((bytes + kPart - 1) / kPart * kPart) {
        nue_vm_reserve_desc desc{};
        desc.struct_size = sizeof desc;
        desc.size = bytes_ + 2 * kPart;
        desc.alignment = kPart;
        void* at = nullptr;
        if (nue_vm_reserve(&desc, &region_, &at) != NUE_OK || nue_vm_commit(region_, kPart, bytes_, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) { std::printf("no memory for the test\n"); std::exit(1); }
        begin_ = static_cast<uint8_t*>(at) + kPart;
    }
    ~Room() { nue_vm_release(region_); }
    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    uint8_t* begin() const { return begin_; }                              // a multiple of 64 KiB
    uint8_t* end() const { return begin_ + bytes_; }
    uint64_t base() const { return reinterpret_cast<uint64_t>(begin_); }
    uint64_t bytes() const { return bytes_; }
    std::span<const uint8_t> last(const uint8_t* from, size_t count) {     // a copy whose end is the end of the room
        if (count) std::memcpy(end() - count, from, count);
        return {end() - count, count};
    }
    template <class T> T read(uint64_t rva) const { T v; std::memcpy(&v, begin_ + rva, sizeof v); return v; }

private:
    static constexpr uint64_t kPart = 0x10000;
    uint64_t bytes_;
    nue_vm_region region_ = 0;
    uint8_t* begin_ = nullptr;
};
