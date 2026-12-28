// The page tables of this processor know "present", "writable" and how a page is cached. PAGE_EXECUTE is therefore the same as PAGE_READONLY, and that is what a query says;
// copy on write does not exist on this console.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {

uint32_t user_protection(uint32_t given) {
    const uint32_t access = given & 0xFF, more = given & (kPageGuard | kPageNoCache | kPageWriteCombine);
    if (given != (access | more) || (more & kPageNoCache && more & kPageWriteCombine)) return 0;
    switch (access) {
        case kPageNoAccess: return more ? 0 : uint32_t(kPageNoAccess);
        case kPageReadOnly: case kPageExecute: case kPageExecuteRead: return kPageReadOnly | more;
        case kPageReadWrite: case kPageExecuteReadWrite: return kPageReadWrite | more;
        default: return 0;                                          // none, several, or one that writes to a copy
    }
}
uint32_t system_protection(uint32_t given) {
    const uint32_t access = given & (kPageReadOnly | kPageReadWrite), more = given & (kPageNoCache | kPageWriteCombine);
    if (given != (access | more) || (more & kPageNoCache && more & kPageWriteCombine)) return 0;
    return access == kPageReadOnly || access == kPageReadWrite ? given : 0;
}

}  // namespace nue::legacy::xbox::system::mm
