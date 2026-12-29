// macOS and iOS: physical memory is a row of memory entries, objects of the kernel that need no name (iOS does not let an app make a shared file by name) and that vm_map puts
// over whatever is at an address in one step. In parts of 1 GiB, as older kernels refuse one of 4 GiB or more.
#if defined(__APPLE__)
#include "memory/host.hpp"

#include <utility>

#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/task_info.h>
#include <mach/vm_map.h>

namespace nue::legacy::ps4::memory {
namespace {

constexpr uint64_t kPart = 1ull << 30;

vm_prot_t host_bits(Access a) { return a == Access::ReadWrite ? VM_PROT_READ | VM_PROT_WRITE : a == Access::Read ? VM_PROT_READ : VM_PROT_NONE; }

class EntryMemory final : public HostMemory {
public:
    explicit EntryMemory(std::vector<mach_port_t> parts) : parts_(std::move(parts)) {}
    ~EntryMemory() override {
        for (const Range& r : pieces_.parts(0, ~0ull)) vm_deallocate(mach_task_self(), vm_address_t(r.first), vm_size_t(r.size()));
        for (const mach_port_t part : parts_) mach_port_deallocate(mach_task_self(), part);
    }
    bool aliases() const override { return true; }
    uint64_t grain() const override { return kPage; }
    bool add_piece(uint64_t address, uint64_t size) override {
        if (!nothing(address, size, VM_FLAGS_FIXED)) return false;
        pieces_.add(address, address + size);
        return true;
    }
    bool commit(uint64_t address, uint64_t size, Access access) override {
        if (protect(address, size, access)) return true;
        clear(address, size);
        return false;
    }
    bool map(uint64_t address, uint64_t size, uint64_t offset, Access access) override {
        for (uint64_t done = 0; done < size;) {
            const uint64_t from = offset + done, n = std::min(size - done, kPart - from % kPart);
            vm_address_t at = vm_address_t(address + done);
            if (vm_map(mach_task_self(), &at, vm_size_t(n), 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, parts_[size_t(from / kPart)], vm_offset_t(from % kPart), FALSE, host_bits(access),
                       VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE) != KERN_SUCCESS) {
                clear(address, size);
                return false;
            }
            done += n;
        }
        return true;
    }
    bool protect(uint64_t address, uint64_t size, Access access) override {
        return vm_protect(mach_task_self(), vm_address_t(address), vm_size_t(size), FALSE, host_bits(access)) == KERN_SUCCESS;
    }
    bool clear(uint64_t address, uint64_t size) override { return nothing(address, size, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE); }

private:
    static bool nothing(uint64_t address, uint64_t size, int flags) {   // addresses that are ours, zeros once somebody may touch them
        vm_address_t at = vm_address_t(address);
        return vm_map(mach_task_self(), &at, vm_size_t(size), 0, flags, MEMORY_OBJECT_NULL, 0, FALSE, VM_PROT_NONE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE) == KERN_SUCCESS;
    }

    const std::vector<mach_port_t> parts_;
    RangeSet pieces_;
};

}  // namespace

std::unique_ptr<HostMemory> make_shared_memory(uint64_t physical_bytes, const PageTable&, std::mutex&, std::string* why) {
    std::vector<mach_port_t> parts;
    for (uint64_t done = 0; done < physical_bytes; done += kPart) {
        const uint64_t bytes = std::min(kPart, physical_bytes - done);
        memory_object_size_t size = bytes;
        mach_port_t part = MACH_PORT_NULL;
        const kern_return_t result = mach_make_memory_entry_64(mach_task_self(), &size, 0, MAP_MEM_NAMED_CREATE | VM_PROT_READ | VM_PROT_WRITE, &part, MACH_PORT_NULL);
        if (result != KERN_SUCCESS || size < bytes) {
            if (why) *why = std::string("mach_make_memory_entry_64: ") + mach_error_string(result);
            if (result == KERN_SUCCESS) mach_port_deallocate(mach_task_self(), part);
            for (const mach_port_t made : parts) mach_port_deallocate(mach_task_self(), made);
            return nullptr;
        }
        parts.push_back(part);
    }
    return std::make_unique<EntryMemory>(std::move(parts));
}

std::vector<Range> free_host_ranges(uint64_t from, uint64_t to) {
    RangeSet taken;
    for (vm_address_t at = vm_address_t(from); at < to;) {
        vm_size_t size = 0;
        vm_region_basic_info_data_64_t info{};
        mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t object = MACH_PORT_NULL;
        if (vm_region_64(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO_64, reinterpret_cast<vm_region_info_t>(&info), &count, &object) != KERN_SUCCESS || !size) break;
        taken.add(uint64_t(at), uint64_t(at) + size);
        at += size;
    }
    return taken.gaps(from, to);
}

HostSpace host_space() {
    HostSpace space{1ull << 47, false};                                 // an address nobody asked for is the first that is free, from below
    task_vm_info_data_t info{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS && info.max_address) space.end = info.max_address;
    return space;
}

}  // namespace nue::legacy::ps4::memory
#endif
