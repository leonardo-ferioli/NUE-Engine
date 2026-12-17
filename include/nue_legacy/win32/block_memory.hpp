// BlockMemory: a portable GuestMemory over one block of host memory standing for the low part of the guest's 4 GiB address window (the main repository's
// nue::legacy::ArenaMemory is the one over a real reserved arena; this one needs nothing from the host and everything in it is always mapped).
//
// It is the memory a host with no real arena uses: tests, tools, and any port that wants the guest in a plain allocation. Layout (guest addresses):
//   [0, 0x10000)                          never mapped (null-pointer guard, like Windows)
//   [0x10000, 0x10000 + window_bytes)     the window the Win32 address space manages (VirtualAlloc, heaps): make_arena_address_space(memory, window_bytes)
//   [0x10000 + window_bytes, total)       allocated by GuestMemory::alloc for objects the host creates for the guest (COM objects, structures)
// Every host pointer comes from host(); no guest address is ever a host address.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include <map>
#include <memory>
#include <mutex>

namespace nue::legacy::win32 {

class BlockMemory final : public GuestMemory {
public:
    static constexpr uint32_t kWindowBase = 0x10000;
    explicit BlockMemory(uint32_t total_bytes = 512u << 20, uint32_t window_bytes = 256u << 20);
    ~BlockMemory() override;
    uint32_t window_bytes() const { return window_bytes_; }

    uint32_t alloc(uint32_t bytes, uint32_t align = 16) override;
    void free(uint32_t address) override;
    uint8_t* host(uint32_t address, uint32_t bytes) override;
    uint32_t address_of(const void* host_pointer) override;
    // Everything from kWindowBase up is mapped and read-write: the protections of the guest's pages are the Win32 address space's business (make_arena_address_space).
    bool readable(uint32_t address, uint32_t bytes) override { return host(address, bytes) != nullptr; }
    bool writable(uint32_t address, uint32_t bytes) override { return host(address, bytes) != nullptr; }
    uint32_t protection(uint32_t address) override { return host(address, 1) ? uint32_t(kPageReadWrite) : 0u; }
    uint32_t protect(uint32_t address, uint32_t bytes, uint32_t) override { return host(address, bytes ? bytes : 1) ? uint32_t(kPageReadWrite) : 0u; }
    nue_result commit(uint32_t address, uint32_t bytes, uint32_t) override { return host(address, bytes ? bytes : 1) ? NUE_OK : NUE_ERR_INVALID_ARGUMENT; }
    nue_result decommit(uint32_t address, uint32_t bytes) override { return host(address, bytes ? bytes : 1) ? NUE_OK : NUE_ERR_INVALID_ARGUMENT; }
    bool identity() const override { return false; }

private:
    std::mutex m_;
    uint8_t* block_ = nullptr;
    uint32_t total_, window_bytes_, zone_base_;
    std::map<uint32_t, uint32_t> free_;     // free ranges of the allocation zone: address -> bytes
    std::map<uint32_t, uint32_t> live_;     // allocated blocks: address -> bytes
};

}  // namespace nue::legacy::win32
