// The kind of a picture, from the first header that says one.
#include "h264_text.hpp"
#include "mpeg_text.hpp"
#include "nue_legacy/host_video/decoder.hpp"
#include "nue_test.h"

using namespace nue::legacy::host_video;

TEST_CASE(h264) {
    const UnitType types[5] = {UnitType::P, UnitType::B, UnitType::I, UnitType::P, UnitType::I};
    const SpsText s{};
    const PpsText p{};
    const Bytes before = Bytes{0, 0, 0, 1, 0x09, 0x10} + s.write() + p.write() + Bytes{0, 0, 1, 0x06, 5, 1, 2, 0x80};       // delimiter, sets, a message
    CHECK(unit_type(Codec::H264, before) == UnitType::Unknown);
    for (uint32_t kind = 0; kind < 10; ++kind) {
        SliceText t;
        t.kind = kind;
        CHECK(unit_type(Codec::H264, before + t.write(s, p)) == types[kind % 5]);
        t.first = 8159;                                 // a longer number before it
        CHECK(unit_type(Codec::H264, t.write(s, p)) == types[kind % 5]);
        t.idr = kind % 5 == SliceI;
        t.part = !t.idr;
        CHECK(unit_type(Codec::H264, t.write(s, p)) == types[kind % 5]);
    }
    SliceText first, second;
    second.kind = SliceB;
    CHECK(unit_type(Codec::H264, first.write(s, p) + second.write(s, p)) == UnitType::I);
    second.kind = 10;                                   // there is no such kind
    CHECK(unit_type(Codec::H264, second.write(s, p)) == UnitType::Unknown);

    const Bytes known = {0, 0, 0, 1, 0x05, 0x88, 0x84, 0x21, 0xA0};       // the slice of a small baseline encoder
    CHECK(unit_type(Codec::H264, known) == UnitType::I);
    CHECK(unit_type(Codec::H264, std::span(known).first(5)) == UnitType::Unknown);
    CHECK(unit_type(Codec::H264, std::span(known).first(6)) == UnitType::I);
    CHECK(unit_type(Codec::H264, {}) == UnitType::Unknown);
}

TEST_CASE(mpeg2) {
    const UnitType types[8] = {UnitType::Unknown, UnitType::I, UnitType::P, UnitType::B, UnitType::I, UnitType::Unknown, UnitType::Unknown, UnitType::Unknown};
    for (uint32_t kind = 0; kind < 8; ++kind)
        for (uint32_t number : {0u, 5u, 1023u}) {
            CHECK(unit_type(Codec::Mpeg2, mpeg_picture(kind, number)) == types[kind]);
            CHECK(unit_type(Codec::Mpeg2, SequenceText().write() + section(0xB8, {0, 8, 0, 0}) + mpeg_picture(kind, number, 0)) == types[kind]);
        }
    CHECK(unit_type(Codec::Mpeg2, SequenceText().write()) == UnitType::Unknown);
    CHECK(unit_type(Codec::Mpeg2, mpeg_picture(PictureI, 4, 1) + mpeg_picture(PictureP, 4, 2)) == UnitType::I);       // two fields
}

TEST_CASE(mpeg4) {
    const UnitType types[4] = {UnitType::I, UnitType::P, UnitType::B, UnitType::P};
    for (uint32_t kind = 0; kind < 4; ++kind) CHECK(unit_type(Codec::DivX, LayerText().write() + mpeg4_picture(kind)) == types[kind]);
    CHECK(unit_type(Codec::DivX, LayerText().write()) == UnitType::Unknown);
    CHECK(unit_type(Codec::DivX, section(0xB6, {})) == UnitType::Unknown);
}

TEST_MAIN_BEGIN
RUN(h264);
RUN(mpeg2);
RUN(mpeg4);
TEST_MAIN_END
