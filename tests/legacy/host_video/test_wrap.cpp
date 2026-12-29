// The example of src/legacy/host_video/README.md, word for word: how a port wraps the decoder of the system. The system here is a stand-in with the manners of the real
// ones: pictures come when they please, in the order they are shown, as NV12, each with the time that went in with its unit.
#include "bit_writer.hpp"
#include "nue_legacy/host_video/decoder.hpp"
#include "nue_test.h"

#include <map>
#include <optional>
#include <tuple>

using namespace nue::legacy::host_video;

namespace {
struct Nv12 {
    int64_t time;
    uint32_t width, height, pitch;
    std::span<const uint8_t> y, uv;
};

class System {                                          // a unit is one byte: the place of its picture
public:
    bool submit(std::span<const uint8_t> unit, int64_t time) {
        drain_ = false;
        if (unit.size() != 1) return false;
        inside_[unit[0]] = time;
        return true;
    }
    std::optional<Nv12> receive() {
        if (inside_.empty() || (inside_.begin()->first != next_ && !drain_)) return std::nullopt;
        const auto [place, time] = *inside_.begin();
        inside_.erase(inside_.begin());
        next_ = uint8_t(place + 1);
        luma_.assign(32 * 16, place);
        chroma_.clear();
        for (int i = 0; i < 16 * 8; ++i) chroma_.push_back(uint8_t(100 + place + (i & 1) * 50));
        return Nv12{time, 32, 16, 32, luma_, chroma_};
    }
    void drain() { drain_ = true; }
    void flush() {
        inside_.clear();
        next_ = 0;
    }

private:
    std::map<uint8_t, int64_t> inside_;
    uint8_t next_ = 0;
    bool drain_ = false;
    Bytes luma_, chroma_;
};

using Out = std::function<void(const Picture&)>;

class Wrapped final : public Decoder {
    System system;
    std::map<int64_t, std::pair<int64_t, uint64_t>> given;                      // time and user of the units that are inside
    int64_t number = 0;
    std::vector<uint8_t> u, v;

    void show(const Out& out) {
        while (const auto f = system.receive()) {
            u.resize(f->uv.size() / 2), v.resize(f->uv.size() / 2);
            for (size_t i = 0; i < u.size(); ++i) u[i] = f->uv[2 * i], v[i] = f->uv[2 * i + 1];
            Picture p;
            p.width = p.crop_width = f->width, p.height = p.crop_height = f->height;
            p.y = f->y, p.u = u, p.v = v, p.y_pitch = f->pitch, p.uv_pitch = f->pitch / 2;
            std::tie(p.time, p.user) = given[f->time];
            given.erase(f->time);
            out(p);
        }
    }

public:
    bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const Out& out) override {
        given[++number] = {time, user};
        const bool good = system.submit(unit, number);                          // its number goes in as its time: not every unit has a time
        show(out);
        return good;
    }
    void flush(const Out& out) override { system.drain(), show(out); }
    void reset() override { system.flush(), given.clear(); }
};
}  // namespace

TEST_CASE(wrapped) {
    set_decoder([](Codec codec) -> std::unique_ptr<Decoder> {
        if (codec == Codec::H264) return std::make_unique<Wrapped>();
        return nullptr;                                                         // black pictures
    });
    const auto decoder = make_decoder(Codec::H264);
    std::vector<int64_t> times;
    std::vector<uint64_t> users;
    const Out out = [&](const Picture& p) {
        const uint8_t place = p.y[0];
        times.push_back(p.time);
        users.push_back(p.user);
        CHECK(p.width == 32 && p.crop_height == 16 && p.y.size() == 32 * 16 && p.u.size() == 16 * 8 / 2 && p.v.size() == p.u.size() && p.uv_pitch == 16);
        for (uint8_t value : p.u) CHECK_EQ(value, 100 + place);
        for (uint8_t value : p.v) CHECK_EQ(value, 150 + place);
    };
    const uint8_t places[] = {0, 3, 1, 2, 5, 4};
    for (uint8_t place : places) CHECK(decoder->decode(Bytes{place}, place % 2 ? no_time : 40 * place, 7000u + place, out));
    CHECK_EQ(users.size(), 6u);
    CHECK((users == std::vector<uint64_t>{7000, 7001, 7002, 7003, 7004, 7005}));
    CHECK((times == std::vector<int64_t>{0, no_time, 80, no_time, 160, no_time}));
    CHECK(!decoder->decode(Bytes{1, 2}, 0, 0, out));
    CHECK(decoder->decode(Bytes{9}, 1, 1, out));
    CHECK_EQ(users.size(), 6u);
    decoder->flush(out);
    CHECK_EQ(users.size(), 7u);
    CHECK(decoder->decode(Bytes{90}, 1, 1, out));
    decoder->reset();
    decoder->flush(out);
    CHECK_EQ(users.size(), 7u);
    set_decoder(nullptr);
}

TEST_MAIN_BEGIN
RUN(wrapped);
TEST_MAIN_END
