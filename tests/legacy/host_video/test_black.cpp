// The pictures themselves, their sizes, and what a black decoder says of units that are damaged or have no picture.
#include "edge.hpp"
#include "h264_text.hpp"
#include "mpeg_text.hpp"
#include "shown.hpp"

#include <algorithm>

using namespace nue::legacy::host_video;

namespace {
bool all(std::span<const uint8_t> plane, uint8_t value) {
    return std::all_of(plane.begin(), plane.end(), [=](uint8_t v) { return v == value; });
}
}  // namespace

TEST_CASE(planes) {
    for (Codec codec : {Codec::H264, Codec::Mpeg2, Codec::DivX}) {
        SpsText s;
        s.order_type = 2;
        s.crop = {2, 1, 0, 4};
        SequenceText m;
        m.width = 1918;
        m.height = 1080;
        m.low_delay = true;
        LayerText l;
        l.width = 1918;
        l.height = 1080;
        l.low_delay = 1;
        const Bytes unit = codec == Codec::H264 ? s.write() + PpsText().write() + SliceText().write(s, PpsText())
                         : codec == Codec::Mpeg2 ? m.write() + mpeg_picture(PictureI, 0) : l.write() + mpeg4_picture(PlaneI);
        const auto decoder = black_decoder(codec);
        int pictures = 0;
        const auto look = [&](const Picture& p) {
            ++pictures;
            CHECK(p.width == 1920 && p.height == 1088);
            CHECK(p.crop_left == (codec == Codec::H264 ? 4u : 0u) && p.crop_top == 0 && p.crop_width == (codec == Codec::H264 ? 1914u : 1918u) && p.crop_height == 1080);
            CHECK(p.y_pitch >= p.width && p.uv_pitch >= p.width / 2);
            CHECK(p.y.size() == size_t(p.y_pitch) * 1088 && p.u.size() == size_t(p.uv_pitch) * 544 && p.v.size() == p.u.size());
            CHECK(all(p.y, 16) && all(p.u, 128) && all(p.v, 128));
            CHECK(p.time == -5 && p.user == 0x123456789ABCDEF0 && p.type == 0);
        };
        CHECK(decoder->decode(unit, -5, 0x123456789ABCDEF0, look));
        CHECK_EQ(pictures, 1);
        CHECK(decoder->decode(unit, 0, 0, nullptr));    // nobody looks
        decoder->flush(nullptr);
    }
}

TEST_CASE(sizes_change) {                               // what waits keeps the size it was decoded with
    SpsText small, large;
    small.across = 40;
    small.down = 30;
    large.id = 3;
    PpsText of_small, of_large;
    of_large.id = 7;
    of_large.sps = 3;
    SliceText idr;
    idr.idr = true;
    SliceText next;
    next.kind = SliceP;
    next.frame_number = 1;
    next.order_low = 2;
    Film film(Codec::H264);
    CHECK_EQ(film.decode(small.write() + of_small.write() + large.write() + of_large.write() + idr.write(small, of_small), 0), 0u);
    CHECK_EQ(film.decode(next.write(small, of_small), 1), 0u);
    idr.pps = 7;                                        // both sets came at the beginning; the slice says which one holds
    CHECK_EQ(film.decode(idr.write(large, of_large), 2), 2u);
    small.across = 20;                                  // the same number again, with another size
    idr.pps = 0;
    CHECK_EQ(film.decode(small.write() + idr.write(small, of_small), 3), 1u);
    film.flush();
    CHECK_EQ(film.shown.size(), 4u);
    const uint32_t widths[] = {640, 640, 1920, 320};
    for (size_t i = 0; i < 4 && i < film.shown.size(); ++i) CHECK(film.shown[i].width == widths[i] && film.shown[i].time == int64_t(i));

    SequenceText before, after;
    after.width = 352;
    after.height = 288;
    Film mpeg(Codec::Mpeg2);
    mpeg.decode(before.write() + mpeg_picture(PictureI, 0), 0);
    mpeg.decode(after.write() + mpeg_picture(PictureI, 0), 1);
    mpeg.flush();
    CHECK(mpeg.shown.size() == 2 && mpeg.shown[0].width == 720 && mpeg.shown[1].width == 352);
}

TEST_CASE(units_without_a_picture) {
    const SpsText s{};
    const PpsText p{};
    Film film(Codec::H264);
    CHECK_EQ(film.decode(s.write(), 0), 0u);
    CHECK(film.good);
    CHECK_EQ(film.decode(p.write(), 0), 0u);
    CHECK(film.good);
    CHECK_EQ(film.decode({0, 0, 1, 0x06, 5, 1, 2, 0x80}, 0), 0u);
    CHECK(film.good);
    CHECK_EQ(film.decode(SliceText().write(s, p), 0), 0u);     // the sets of the units before
    CHECK(film.good && film.flush() == 1 && film.shown[0].width == 1920);

    Film two(Codec::Mpeg2), four(Codec::DivX);
    two.decode(SequenceText().write(), 0);
    CHECK(two.good && two.flush() == 0);
    four.decode(LayerText().write(), 0);
    CHECK(four.good && four.flush() == 0);
}

TEST_CASE(damaged_units) {
    const SpsText s{};
    const PpsText p{};
    for (Codec codec : {Codec::H264, Codec::Mpeg2, Codec::DivX}) {
        Film film(codec);
        film.decode({}, 0);
        CHECK(!film.good);
        film.decode({1, 2, 3, 4, 5, 6, 7, 8}, 0);       // no start code
        CHECK(!film.good);
        film.decode(codec == Codec::H264 ? SliceText().write(s, p) : codec == Codec::Mpeg2 ? mpeg_picture(PictureI, 0) : mpeg4_picture(PlaneI), 0);
        CHECK(!film.good);                              // how large would it be?
        CHECK_EQ(film.flush(), 0u);
    }

    Film film(Codec::H264);
    film.decode(s.write() + p.write() + SliceText().write(s, p), 0);
    CHECK(film.good);
    Bytes half = s.write();
    half.resize(half.size() - 4);
    film.decode(half + SliceText().write(s, p), 1);     // a damaged set is told, and the one that was there goes on
    CHECK(!film.good);
    film.decode({0, 0, 1, 0x41}, 2);                    // a slice with nothing in it
    CHECK(!film.good);
    CHECK_EQ(film.flush(), 2u);

    Film two(Codec::Mpeg2);
    two.decode(SequenceText().write() + mpeg_picture(PictureI, 0), 0);
    two.decode(section(0x01, {1, 2, 3}), 1);            // a slice of no picture
    CHECK(!two.good);
    two.decode(mpeg_picture(6, 0), 2);                  // a kind that does not exist
    CHECK(!two.good);
    CHECK_EQ(two.flush(), 1u);
}

TEST_CASE(cut) {                                        // the unit ends anywhere: a picture comes when the size and its kind are there, and never more than one
    Edge edge(4096);
    const SpsText s{};
    const PpsText p{};
    const Bytes sizes[3] = {s.write(), SequenceText().write(), LayerText().write()};
    const Bytes pictures[3] = {p.write() + SliceText().write(s, p), mpeg_picture(PictureP, 3), mpeg4_picture(PlaneP)};
    for (uint32_t codec = 0; codec < 3; ++codec) {
        const Bytes unit = sizes[codec] + pictures[codec];
        for (size_t length = 0; length <= unit.size(); ++length) {
            const auto decoder = black_decoder(Codec(codec));
            size_t came = 0;
            const auto out = [&](const Picture&) { ++came; };
            const bool good = decoder->decode(edge.put(std::span(unit).first(length)), 0, 0, out);
            decoder->flush(out);
            CHECK(came <= 1);
            if (length < 4) CHECK(!good);
            if (length <= sizes[codec].size() + 4) CHECK_EQ(came, 0u);
            if (length == unit.size()) CHECK(good && came == 1);
        }
    }
}

// Any damage: nothing is read past the end, no more pictures come out than went in, and each says what it holds.
TEST_CASE(noise) {
    Edge edge(8192);
    Random random;
    const uint32_t kinds[3] = {SliceP, SliceB, SliceI};
    for (int round = 0; round < 400; ++round) {
        const Codec codec = Codec(round % 3);
        SpsText s;
        s.frames_only = round & 8;
        s.order_type = (round & 16) ? 1 : 0;
        s.cycle = {INT32_MAX, -INT32_MAX, 4};
        s.across = 4;
        s.down = 4;
        PpsText p;
        p.weighted = round & 32;
        const auto decoder = black_decoder(codec);
        int went_in = 0, came_out = 0;
        const std::function<void(const Picture&)> out = [&](const Picture& picture) {
            ++came_out;
            CHECK(picture.y.size() == size_t(picture.y_pitch) * picture.height && picture.u.size() == size_t(picture.uv_pitch) * (picture.height / 2));
            CHECK(!picture.y.empty() && picture.y[0] == 16 && picture.y.back() == 16 && picture.v.back() == 128);
        };
        for (int i = 0; i < 12; ++i) {
            Bytes unit;
            if (codec == Codec::H264) {
                SliceText t;
                t.kind = kinds[random(3)];
                t.idr = i == 0;
                t.field = !s.frames_only && random(2) != 0;
                t.bottom = random(2) != 0;
                t.frame_number = random(16);
                t.order_low = random(256);
                if (random(4) == 0) t.operations = {5};
                unit = (i % 4 == 0 ? s.write() + p.write() : Bytes()) + t.write(s, p);
            } else if (codec == Codec::Mpeg2) {
                unit = (i % 4 == 0 ? SequenceText().write() : Bytes()) + mpeg_picture(1 + random(3), uint32_t(i), 1 + random(3));
            } else {
                unit = (i % 4 == 0 ? LayerText().write() : Bytes()) + mpeg4_picture(random(4));
            }
            for (uint32_t n = random(4); n > 0; --n) unit[random(uint32_t(unit.size()))] ^= uint8_t(1u << random(8));
            unit.resize(unit.size() - random(3));
            decoder->decode(edge.put(unit), i, uint64_t(i), out);
            ++went_in;
            CHECK(came_out <= went_in);
        }
        decoder->flush(out);
        CHECK(came_out <= went_in);
        const int before = came_out;
        decoder->flush(out);
        CHECK_EQ(came_out, before);
    }
}

TEST_MAIN_BEGIN
RUN(planes);
RUN(sizes_change);
RUN(units_without_a_picture);
RUN(damaged_units);
RUN(cut);
RUN(noise);
TEST_MAIN_END
