// From a guest address to the host function that answers it: recompiled functions, functions of the host that the guest may call (imports, callbacks), and the places
// inside functions where execution can resume (resume.hpp). A hash table: any address of the 32-bit space, one probe for most calls, about 50 bytes per function.
//
// It is filled before the guest runs, or by the thread that runs it. An image that replaces another (a launcher that starts the game) gets a table of its own.
#pragma once
#include "nue_legacy/x86/context.h"

#include <string_view>
#include <vector>

namespace nue::legacy::x86 {

enum : uint32_t { kFunctionPlain = 0, kFunctionResume = 1 };    // Resume: not called but thrown to (resume.hpp)

class FunctionTable {
public:
    struct Entry { X86Function* function = nullptr; const char* name = nullptr; uint32_t address = 0, kind = kFunctionPlain; };

    FunctionTable();
    // `name` is for logs and must outlive the table; null for recompiled functions. Setting an address again replaces it.
    void set(uint32_t address, X86Function* function, uint32_t kind = kFunctionPlain, const char* name = nullptr);
    void clear(uint32_t address);
    size_t size() const { return count_; }

    const Entry* find(uint32_t address) const {
        for (uint32_t at = address * 0x9E3779B1u >> shift_;; ++at) {
            const Entry& e = entries_[at & mask_];
            if (e.address == address && e.function) [[likely]] return &e;
            if (!e.function && !e.address) return nullptr;        // never used. A cleared entry keeps its address, so that the probe goes on
        }
    }

private:
    void grow();
    std::vector<Entry> entries_;
    uint32_t mask_ = 0, shift_ = 0;
    size_t count_ = 0, used_ = 0;
};

}  // namespace nue::legacy::x86
