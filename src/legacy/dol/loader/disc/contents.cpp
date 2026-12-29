#include "disc/contents.hpp"

#include "read.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

namespace nue::legacy::dol::loader {

void Contents::add(uint64_t offset, std::span<const uint8_t> memory) {
    Piece p;
    p.end = offset + memory.size();
    p.memory = memory.data();
    insert(offset, std::move(p));
}

void Contents::add(uint64_t offset, uint64_t size, std::string path) {
    Piece p;
    p.end = offset + size;
    p.path = std::make_shared<const std::string>(std::move(path));
    insert(offset, std::move(p));
}

// Puts the piece where nothing is yet, cut into as many as there are gaps.
void Contents::insert(uint64_t begin, Piece piece) {
    grow(piece.end);
    const uint64_t start = begin;
    auto next = pieces_.upper_bound(begin);
    if (next != pieces_.begin()) begin = std::max(begin, std::prev(next)->second.end);
    while (begin < piece.end) {
        const uint64_t to = next == pieces_.end() ? piece.end : std::min(piece.end, next->first);
        if (to > begin) {
            Piece part = piece;
            part.end = to;
            part.skip = begin - start;
            pieces_.emplace_hint(next, begin, std::move(part));
        }
        if (next == pieces_.end()) break;
        begin = next->second.end;
        ++next;
    }
}

bool Contents::read(uint64_t offset, std::span<uint8_t> to) {
    if (!within(offset, to.size(), size_)) return false;
    auto next = pieces_.upper_bound(offset);
    if (next != pieces_.begin() && std::prev(next)->second.end > offset) --next;
    while (!to.empty()) {
        size_t n = to.size();
        if (next == pieces_.end() || next->first > offset) {
            if (next != pieces_.end()) n = size_t(std::min<uint64_t>(n, next->first - offset));
            std::memset(to.data(), 0, n);
        } else {
            const Piece& p = next->second;
            const uint64_t at = offset - next->first + p.skip;
            n = size_t(std::min<uint64_t>(n, p.end - offset));
            if (p.memory) std::memcpy(to.data(), p.memory + at, n);
            else {
                const std::shared_ptr<HostFile> file = p.path->empty() ? nullptr : files_.get(*p.path);
                if (!file || !file->read(at, to.first(n))) return false;
            }
            ++next;
        }
        offset += n;
        to = to.subspan(n);
    }
    return true;
}

}  // namespace nue::legacy::dol::loader
