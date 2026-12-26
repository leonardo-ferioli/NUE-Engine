// From a guest address to the host function that answers it. Every call the recompiler cannot name goes through this table: pointers, imports, functions the port
// replaces. An address is any value of 32 bits, in as many ranges as the program needs (the executable, its modules, import slots, addresses the layer hands out).
// An address nobody registered answers with the `miss` function, which reads the address in the context (`target`): a lookup never gives null.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

namespace nue::legacy::ppc {

using PPCAnyFunction = void (*)();      // cast to the profile's PPCFunction before the call

class PPCFunctionTable {
public:
    static constexpr uint32_t kPageBytes = 65536, kSlots = kPageBytes / 4;

    explicit PPCFunctionTable(PPCAnyFunction miss);
    ~PPCFunctionTable();
    PPCFunctionTable(const PPCFunctionTable&) = delete;
    PPCFunctionTable& operator=(const PPCFunctionTable&) = delete;

    PPCAnyFunction find(uint32_t address) const {
        return pages_[address >> 16].load(std::memory_order_acquire)[(address & 0xFFFF) >> 2].load(std::memory_order_relaxed);
    }
    // From any thread, while guest code runs. The address must be a multiple of 4. set() with null is clear().
    void set(uint32_t address, PPCAnyFunction function);
    void clear(uint32_t address) { set(address, nullptr); }
    void clear(uint32_t first, uint32_t bytes);
    PPCAnyFunction miss() const { return miss_; }

private:
    using Slot = std::atomic<PPCAnyFunction>;
    std::unique_ptr<std::atomic<Slot*>[]> pages_;       // 65536; those without a function share one page full of `miss`
    std::unique_ptr<Slot[]> empty_;
    PPCAnyFunction miss_;
    std::mutex grow_;
};

}  // namespace nue::legacy::ppc
