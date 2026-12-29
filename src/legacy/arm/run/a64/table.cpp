#include "table.hpp"
#include "nue_legacy/arm/stop.hpp"

namespace nue::legacy::arm::a64_run {

Table::Table(const A64Module& m) : entries_(m.entries), module_(&m), entry_count_(m.entry_count), image_bytes_(m.image_bytes) {
    const size_t count = size_t(m.image_bytes) / 128 + 1;
    storage_.reset(new uint64_t[count]());
    lines_ = storage_.get();
    uint32_t next = 0;
    for (size_t line = 0; line < count; ++line) {
        uint64_t starts = 0;
        const uint32_t before = next;
        for (; next < m.entry_count && m.entries[next].offset >> 7 == line; ++next) {
            const A64Entry& e = m.entries[next];
            if (e.offset & 3 || e.offset >= m.image_bytes || !e.function || (next && m.entries[next - 1].offset >= e.offset)) break;
            starts |= uint64_t(1) << (e.offset >> 2 & 31);
        }
        storage_[line] = starts | uint64_t(before) << 32;
    }
    if (next != m.entry_count)
        stop("arm: the list of functions of %s is wrong at number %u (0x%x): out of order, outside the image of 0x%x bytes, or no function", m.name, next, m.entries[next].offset, m.image_bytes);
}
bool Table::still(const A64Module& m) const { return m.entries == entries_ && m.entry_count == entry_count_ && m.image_bytes == image_bytes_; }

}  // namespace nue::legacy::arm::a64_run
