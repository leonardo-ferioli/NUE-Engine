#include "usernet/fragments.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
namespace {
constexpr size_t kMostOpen = 8, kLongest = 65535 - 20;
}  // namespace

const Packet* Fragments::add(const Packet& piece) {
    const size_t end = piece.offset + piece.data.size();
    if (piece.data.empty() || end > kLongest || (piece.more && piece.data.size() % 8)) return nullptr;
    auto at = std::find_if(open_.begin(), open_.end(), [&](const Open& o) {
        return o.packet.id == piece.id && o.packet.protocol == piece.protocol && o.packet.from == piece.from && o.packet.to == piece.to;
    });
    if (at == open_.end()) {
        if (open_.size() == kMostOpen) open_.pop_front();    // its other pieces were lost
        at = open_.insert(open_.end(), Open{});
        at->packet = piece;
        at->header.assign(piece.header.begin(), piece.header.end());
    }
    Open& o = *at;
    if (o.data.size() < end) {
        o.data.resize(end);
        o.have.resize((end + 7) / 8);
    }
    std::copy(piece.data.begin(), piece.data.end(), o.data.begin() + std::ptrdiff_t(piece.offset));
    std::fill(o.have.begin() + std::ptrdiff_t(piece.offset / 8), o.have.begin() + std::ptrdiff_t((end + 7) / 8), true);
    if (!piece.more) o.length = end;
    if (!piece.offset) o.header.assign(piece.header.begin(), piece.header.end());
    if (!o.length || o.data.size() != o.length || !std::all_of(o.have.begin(), o.have.end(), [](bool b) { return b; })) return nullptr;

    done_ = std::move(o);
    open_.erase(at);
    done_.packet.more = false;
    done_.packet.offset = 0;
    done_.packet.header = done_.header;
    done_.packet.data = done_.data;
    return &done_.packet;
}

}  // namespace nue::legacy::gamecube::usernet
