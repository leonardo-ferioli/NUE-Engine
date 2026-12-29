// What the DSP's ROM does after a reset: it says that it is ready, and then takes pairs of mails, a name and a value, that tell where a program lies and where it begins.
#pragma once
#include "common/note.hpp"

#include <cstdint>

namespace nue::legacy::dol::audio {

class Loader {
public:
    static constexpr uint32_t kReady = 0x8071FEED;
    enum class Answer { None, Unknown /* the mail made no sense */, Start };

    uint32_t address = 0, length = 0, start = 0;                    // main memory; bytes; words in the DSP's program memory

    Answer mail(uint32_t value) {
        if (!name_) {
            if (value >> 16 != 0x80F3) return Answer::Unknown;
            name_ = value;
            return Answer::None;
        }
        const uint32_t name = name_;
        name_ = 0;
        switch (name) {
            case 0x80F3A001: address = value; break;
            case 0x80F3A002: length = value & 0xFFFF; break;
            case 0x80F3C002: break;                                 // where it goes in the program memory
            case 0x80F3B002:                                        // how many bytes go into the data memory. Its address has a name of its own, which the SDK never sends
                if (value & 0xFFFF) DOL_AUDIO_LOG(NUE_LOG_INFO, "a DSP program comes with %u bytes of data", unsigned(value & 0xFFFF));
                break;
            case 0x80F3D001: start = value & 0xFFFF; return Answer::Start;
            default: DOL_AUDIO_LOG(NUE_LOG_WARN, "the DSP's ROM gets a pair it does not know: %08X %08X", unsigned(name), unsigned(value)); break;
        }
        return Answer::None;
    }

private:
    uint32_t name_ = 0;
};

}  // namespace nue::legacy::dol::audio
