// What came out of a decoder.
#pragma once
#include "bit_writer.hpp"
#include "nue_legacy/host_video/decoder.hpp"

struct Shown {
    int64_t time;
    uint64_t user;
    uint32_t type, width, height;
};

struct Film {
    std::unique_ptr<nue::legacy::host_video::Decoder> decoder;
    std::vector<Shown> shown;
    uint64_t units = 0;                                 // numbers the units; the number comes back as `user`

    explicit Film(nue::legacy::host_video::Codec codec) : decoder(nue::legacy::host_video::black_decoder(codec)) {}

    std::function<void(const nue::legacy::host_video::Picture&)> out() {
        return [this](const nue::legacy::host_video::Picture& p) { shown.push_back({p.time, p.user, p.type, p.width, p.height}); };
    }
    // How many pictures came out for this one.
    size_t decode(const Bytes& unit, int64_t time) {
        const size_t before = shown.size();
        good = decoder->decode(unit, time, units++, out());
        return shown.size() - before;
    }
    size_t flush() {
        const size_t before = shown.size();
        decoder->flush(out());
        return shown.size() - before;
    }
    std::vector<int64_t> times() const {
        std::vector<int64_t> all;
        for (const Shown& s : shown) all.push_back(s.time);
        return all;
    }
    std::vector<uint64_t> users() const {
        std::vector<uint64_t> all;
        for (const Shown& s : shown) all.push_back(s.user);
        return all;
    }
    bool good = false;                                  // what the last unit was called
};
