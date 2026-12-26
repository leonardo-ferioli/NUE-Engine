// The XMA contexts at work. The decoder is the Xbox 360's unit of NUE (legacy_x360): it gets a big-endian copy of the title's context, in the private part of the
// audio memory, and what it reports there is written back to the title. One thread at a time, and the contexts of the title are only touched inside these calls.
#pragma once
#include "acp/contexts.hpp"

#include <memory>
#include <vector>

namespace nue::legacy::x360 { class XmaUnit; }

namespace nue::legacy::xone::audio::acp {

class XmaVoices {
public:
    XmaVoices();
    ~XmaVoices();
    bool start(uint32_t i);                                 // the title filled context i. false: it is empty, there is no such context, or no memory
    bool input(uint32_t i, uint32_t which);                 // it filled one of the two input buffers
    uint32_t channels(uint32_t i) const;                    // 0: not started
    bool read(uint32_t i, float* const* out);               // the next 128 samples per channel; false: the input ended
private:
    struct Group;
    static constexpr uint32_t kGroup = 32;
    Group* group(uint32_t i, bool make);
    void decode(Group& g, uint32_t i);
    std::vector<std::unique_ptr<Group>> groups_;
};

}  // namespace nue::legacy::xone::audio::acp
