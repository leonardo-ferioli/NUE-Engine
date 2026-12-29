// The order of a black decoder for the MPEGs, where only the kinds of the pictures give it.
#include "mpeg_text.hpp"
#include "nue_test.h"
#include "shown.hpp"

using namespace nue::legacy::host_video;

namespace {
int64_t at(int place) { return 90000 + 3600 * int64_t(place); }

bool rising(const Film& film) {
    for (size_t i = 1; i < film.shown.size(); ++i)
        if (film.shown[i].time <= film.shown[i - 1].time) return false;
    return true;
}
}  // namespace

TEST_CASE(i_p_b_b) {
    for (Codec codec : {Codec::Mpeg2, Codec::DivX}) {
        const bool four = codec == Codec::DivX;
        Film film(codec);
        const auto give = [&](char kind, int place) {
            Bytes unit = four ? mpeg4_picture(kind == 'I' ? PlaneI : kind == 'P' ? PlaneP : PlaneB) : mpeg_picture(kind == 'I' ? PictureI : kind == 'P' ? PictureP : PictureB, uint32_t(place));
            if (kind == 'I') unit = (four ? LayerText().write() : SequenceText().write()) + unit;
            const size_t out = film.decode(unit, at(place));
            CHECK(film.good);
            return out;
        };
        CHECK_EQ(give('I', 0), 0u);
        CHECK_EQ(give('P', 3), 1u);
        CHECK_EQ(give('B', 1), 1u);
        CHECK_EQ(give('B', 2), 1u);
        CHECK_EQ(give('P', 6), 1u);
        CHECK_EQ(give('B', 4), 1u);
        CHECK_EQ(give('B', 5), 1u);
        CHECK_EQ(give('I', 9), 1u);                     // an open group: the two before it need it
        CHECK_EQ(give('B', 7), 1u);
        CHECK_EQ(give('B', 8), 1u);
        CHECK_EQ(film.flush(), 1u);
        CHECK_EQ(film.flush(), 0u);
        CHECK(rising(film));
        CHECK((film.users() == std::vector<uint64_t>{0, 2, 3, 1, 5, 6, 4, 8, 9, 7}));
        CHECK(film.shown[0].type == 0 && film.shown[1].type == 2 && film.shown[3].type == 1);
        const uint32_t width = four ? 640 : 720, height = four ? 480 : 576;
        for (const Shown& s : film.shown) CHECK(s.width == width && s.height == height);
    }
}

TEST_CASE(low_delay) {                                  // no B pictures: nothing waits
    SequenceText s;
    s.low_delay = true;
    Film two(Codec::Mpeg2);
    CHECK_EQ(two.decode(s.write() + mpeg_picture(PictureI, 0), at(0)), 1u);
    CHECK_EQ(two.decode(mpeg_picture(PictureP, 1), at(1)), 1u);
    CHECK_EQ(two.flush(), 0u);
    LayerText l;
    l.low_delay = 1;
    Film four(Codec::DivX);
    CHECK_EQ(four.decode(l.write() + mpeg4_picture(PlaneI), at(0)), 1u);
    CHECK_EQ(four.decode(mpeg4_picture(PlaneS), at(1)), 1u);

    // The next sequence has B pictures again.
    CHECK_EQ(two.decode(SequenceText().write() + mpeg_picture(PictureI, 0), at(2)), 0u);
    CHECK_EQ(two.decode(s.write() + mpeg_picture(PictureI, 0), at(3)), 2u);
    CHECK(rising(two));
}

TEST_CASE(fields) {
    Film film(Codec::Mpeg2);
    // Two fields in units of their own are one picture, with the time of the first; they may be of two kinds.
    CHECK_EQ(film.decode(SequenceText().write() + mpeg_picture(PictureI, 0, 1), at(0)), 0u);
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 0, 2), at(0) + 1800), 0u);
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 3, 1), at(3)), 0u);
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 3, 2), at(3) + 1800), 1u);
    CHECK_EQ(film.decode(mpeg_picture(PictureB, 1, 2), at(1)), 0u);              // the lower one first
    CHECK_EQ(film.decode(mpeg_picture(PictureB, 1, 1), at(1) + 1800), 1u);
    CHECK_EQ(film.decode(mpeg_picture(PictureB, 2, 1) + mpeg_picture(PictureB, 2, 2), at(2)), 1u);        // both in one
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 4, 1), at(4)), 0u);              // its half is lost
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 5, 2), at(5)), 1u);              // not this one: another picture
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 5, 2), at(6)), 1u);              // nor one of the same side
    CHECK_EQ(film.flush(), 2u);
    CHECK(rising(film));
    CHECK((film.users() == std::vector<uint64_t>{0, 4, 6, 2, 7, 8, 9}));
}

TEST_CASE(mpeg1) {
    SequenceText s;
    s.extended = false;
    s.width = 352;
    s.height = 240;
    Film film(Codec::Mpeg2);
    CHECK_EQ(film.decode(s.write() + mpeg_picture(PictureI, 0, 0), at(0)), 0u);
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 2, 0), at(2)), 1u);
    CHECK_EQ(film.decode(mpeg_picture(PictureB, 1, 0), at(1)), 1u);
    CHECK_EQ(film.decode(mpeg_picture(PictureD, 3, 0), at(3)), 1u);
    CHECK_EQ(film.flush(), 1u);
    CHECK(rising(film) && film.shown[0].width == 352 && film.shown[0].height == 240);
}

TEST_CASE(without_times) {
    Film film(Codec::Mpeg2);
    film.decode(SequenceText().write() + mpeg_picture(PictureI, 0), no_time);
    film.decode(mpeg_picture(PictureP, 2), 5);
    film.decode(mpeg_picture(PictureB, 1), no_time);
    film.flush();
    CHECK((film.users() == std::vector<uint64_t>{0, 2, 1}));
    CHECK((film.times() == std::vector<int64_t>{no_time, no_time, 5}));
}

TEST_CASE(start_somewhere_else) {
    Film film(Codec::Mpeg2);
    film.decode(SequenceText().write() + mpeg_picture(PictureI, 0), at(0));
    film.decode(mpeg_picture(PictureP, 9, 1), at(9));
    film.decoder->reset();
    CHECK_EQ(film.flush(), 0u);
    CHECK_EQ(film.decode(mpeg_picture(PictureP, 9, 2), at(9)), 0u);              // its first half was forgotten with the rest
    CHECK(film.good);
    CHECK_EQ(film.decode(mpeg_picture(PictureI, 0), at(20)), 1u);                // the size still holds
    CHECK_EQ(film.flush(), 1u);
    CHECK((film.users() == std::vector<uint64_t>{2, 3}));
}

TEST_MAIN_BEGIN
RUN(i_p_b_b);
RUN(low_delay);
RUN(fields);
RUN(mpeg1);
RUN(without_times);
RUN(start_somewhere_else);
TEST_MAIN_END
