// Bytes whose last one is the last of a page, with nothing after it: whoever reads further than the end ends the test.
#pragma once
#include "nue/vm.h"
#include "nue_test.h"

#include <cstdint>
#include <cstring>
#include <span>

class Edge {
public:
    explicit Edge(size_t most) {
        nue_vm_info info;
        NUE_STRUCT_INIT(&info);
        CHECK(nue_vm_get_info(&info) >= 0);
        size_ = (most / info.page_size + 1) * info.page_size;
        nue_vm_reserve_desc d;
        NUE_STRUCT_INIT(&d);
        d.size = size_ + info.page_size;
        void* base = nullptr;
        CHECK(nue_vm_reserve(&d, &region_, &base) >= 0);
        CHECK(nue_vm_commit(region_, 0, size_, NUE_VM_READ | NUE_VM_WRITE) >= 0);
        base_ = static_cast<uint8_t*>(base);
    }
    ~Edge() { nue_vm_release(region_); }
    Edge(const Edge&) = delete;
    Edge& operator=(const Edge&) = delete;

    std::span<const uint8_t> put(std::span<const uint8_t> bytes) {
        uint8_t* at = base_ + size_ - bytes.size();
        if (!bytes.empty()) std::memcpy(at, bytes.data(), bytes.size());
        return {at, bytes.size()};
    }

private:
    nue_vm_region region_ = 0;
    uint8_t* base_ = nullptr;
    size_t size_ = 0;
};
