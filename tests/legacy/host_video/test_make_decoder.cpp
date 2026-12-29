// The decoder of a port is the one that make_decoder() gives; without it the black one, and the log says so once.
#include "h264_text.hpp"
#include "mpeg_text.hpp"
#include "nue/core.h"
#include "nue_legacy/host_video/decoder.hpp"
#include "nue_test.h"

#include <string>
#include <thread>

using namespace nue::legacy::host_video;

namespace {
struct Mine final : Decoder {                           // gives every unit back at once, as one grey line
    Codec codec;
    int* alive;
    Mine(Codec c, int* count) : codec(c), alive(count) { ++*alive; }
    ~Mine() override { --*alive; }
    bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const std::function<void(const Picture&)>& out) override {
        Picture p;
        p.width = uint32_t(unit.size());
        p.height = 1;
        p.y = unit;
        p.time = time;
        p.user = user;
        out(p);
        return true;
    }
    void flush(const std::function<void(const Picture&)>&) override {}
    void reset() override {}
};

struct Heard {                                          // what this module writes to the log
    std::vector<std::string> lines;
    nue_log_sink_id id = 0;
    Heard() {
        nue_log_sink_desc d;
        NUE_STRUCT_INIT(&d);
        d.kind = NUE_LOG_SINK_CALLBACK;
        d.min_level = NUE_LOG_TRACE;
        d.userdata = this;
        d.callback = [](void* self, const nue_log_record* record) {
            if (std::string(record->tag) == "host_video") static_cast<Heard*>(self)->lines.push_back(record->message);
        };
        CHECK(nue_log_add_sink(&d, &id) >= 0);
    }
    ~Heard() { nue_log_remove_sink(id); }
};

size_t pictures(Decoder& decoder, const Bytes& unit) {
    size_t count = 0;
    const auto out = [&](const Picture& p) { count += p.width == 720 || p.width == 1920 || p.width == 640; };
    CHECK(decoder.decode(unit, 0, 0, out));
    decoder.flush(out);
    return count;
}
}  // namespace

TEST_CASE(black_without_one) {
    Heard heard;
    const Codec codecs[3] = {Codec::H264, Codec::Mpeg2, Codec::DivX};
    const Bytes units[3] = {SpsText().write() + PpsText().write() + SliceText().write(SpsText(), PpsText()), SequenceText().write() + mpeg_picture(PictureI, 0),
                            LayerText().write() + mpeg4_picture(PlaneI)};
    const char* names[3] = {"H.264", "MPEG-2", "DivX"};
    CHECK(black_decoder(Codec::H264) != nullptr);       // who asks for a black one knows it
    CHECK(heard.lines.empty());
    for (int i = 0; i < 3; ++i) {
        for (int again = 0; again < 3; ++again) {
            const auto decoder = make_decoder(codecs[i]);
            CHECK(decoder != nullptr);
            if (decoder) CHECK_EQ(pictures(*decoder, units[i]), 1u);
        }
        CHECK_EQ(heard.lines.size(), size_t(i) + 1);    // once for each codec
        if (heard.lines.empty()) continue;
        CHECK(heard.lines.back().find(names[i]) != std::string::npos);
        CHECK(heard.lines.back().find("set_decoder") != std::string::npos);     // and where one is plugged in
    }
}

TEST_CASE(the_ports_own) {
    int alive = 0, asked = 0;
    set_decoder([&](Codec codec) -> std::unique_ptr<Decoder> {
        ++asked;
        if (codec == Codec::DivX) return nullptr;       // it has none for this
        if (codec == Codec::Mpeg2) return black_decoder(codec);
        CHECK(make_decoder(Codec::DivX) != nullptr);    // it may ask back
        return std::make_unique<Mine>(codec, &alive);
    });
    auto first = make_decoder(Codec::H264), second = make_decoder(Codec::H264);
    CHECK(alive == 2 && first != second);
    const Mine* mine = dynamic_cast<Mine*>(first.get());
    CHECK(mine != nullptr && mine->codec == Codec::H264);
    const Bytes unit = {9, 8, 7};
    int came = 0;
    CHECK(first->decode(unit, 11, 12, [&](const Picture& p) { came += p.y.data() == unit.data() && p.width == 3 && p.time == 11 && p.user == 12; }));
    CHECK_EQ(came, 1);
    first.reset();
    CHECK_EQ(alive, 1);

    CHECK_EQ(asked, 4);
    const auto fallen_back = make_decoder(Codec::DivX);
    CHECK_EQ(asked, 5);
    CHECK_EQ(pictures(*fallen_back, LayerText().write() + mpeg4_picture(PlaneI)), 1u);

    set_decoder(nullptr);                               // the ones that were made go on
    CHECK_EQ(alive, 1);
    CHECK(second->decode(unit, 0, 0, [](const Picture&) {}));
    const auto black = make_decoder(Codec::H264);
    CHECK_EQ(asked, 5);
    CHECK(dynamic_cast<Mine*>(black.get()) == nullptr);
}

TEST_CASE(threads) {                                    // a console may play two films while a port changes its mind
    std::vector<std::thread> threads;
    int made[4] = {};
    for (int& count : made)
        threads.emplace_back([&count] {
            for (int i = 0; i < 2000; ++i) count += make_decoder(Codec(i % 3)) != nullptr;
        });
    for (int i = 0; i < 500; ++i) set_decoder((i & 1) ? MakeDecoder() : MakeDecoder([](Codec codec) { return codec == Codec::H264 ? black_decoder(codec) : nullptr; }));
    for (std::thread& t : threads) t.join();
    for (int count : made) CHECK_EQ(count, 2000);
    set_decoder(nullptr);
}

TEST_MAIN_BEGIN
RUN(black_without_one);
RUN(the_ports_own);
RUN(threads);
TEST_MAIN_END
