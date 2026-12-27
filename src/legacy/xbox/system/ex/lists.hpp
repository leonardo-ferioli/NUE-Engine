// Lists in guest memory, as the kernel links them: a head and entries that name each other by address, in a circle.
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system {

inline void make_empty(Kernel& k, uint32_t head) { *k.ptr<ListEntry>(head) = {head, head}; }
inline bool is_empty(Kernel& k, uint32_t head) { return k.ptr<ListEntry>(head)->Flink == head; }
inline void insert_before(Kernel& k, uint32_t place, uint32_t entry) {
    const uint32_t before = k.ptr<ListEntry>(place)->Blink;
    *k.ptr<ListEntry>(entry) = {place, before};
    k.ptr<ListEntry>(before)->Flink = entry;
    k.ptr<ListEntry>(place)->Blink = entry;
}
inline void remove_entry(Kernel& k, uint32_t entry) {
    const ListEntry e = *k.ptr<ListEntry>(entry);
    k.ptr<ListEntry>(e.Blink)->Flink = e.Flink;
    k.ptr<ListEntry>(e.Flink)->Blink = e.Blink;
}

}  // namespace nue::legacy::xbox::system
