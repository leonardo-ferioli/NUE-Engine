// Pictures between decoding and showing.
#pragma once
#include "black/held.hpp"

namespace nue::legacy::host_video {

class ShowOrder {
public:
    void add(const Held& picture) { held_.push_back(picture); }
    size_t size() const { return held_.size(); }
    // Takes the one that is shown first of those that are here: by the counts of the stream if every picture has one of its own, else by their times if every
    // picture has one, else the one that came first. Not when it is empty.
    Held take();
    void clear() { held_.clear(); }

private:
    std::vector<Held> held_;                            // as they came; 17 at the most
};

}  // namespace nue::legacy::host_video
