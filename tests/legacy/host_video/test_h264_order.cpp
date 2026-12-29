// The pictures of a black decoder come out in the order they are shown, as soon as the stream allows it, whatever way it numbers them.
#include "h264_text.hpp"
#include "nue_test.h"
#include "shown.hpp"

#include <algorithm>

using namespace nue::legacy::host_video;

namespace {
SpsText with_reorder(uint32_t pictures) {
    SpsText s;
    s.vui.emplace();
    s.vui->restriction = true;
    s.vui->reorder = pictures;
    s.vui->buffering = 4;
    return s;
}

// A film whose pictures have a place in the show. The count is twice the place, as encoders write it; times go up by 3003, that of the first is 1000.
struct Writer {
    SpsText sps;
    PpsText pps;
    Film film{Codec::H264};
    uint32_t references = 0;                            // since the last IDR picture: this is frame_num
    int64_t begin = 0;                                  // the place of the last IDR picture
    bool sets_written = false;

    SliceText slice(uint32_t kind, int64_t place, bool reference) const {
        SliceText t;
        t.kind = kind;
        t.reference = reference;
        t.frame_number = references & ((1u << sps.frame_number_bits) - 1);
        t.order_low = uint32_t(2 * (place - begin)) & ((1u << sps.order_bits) - 1);
        return t;
    }
    size_t give(const SliceText& t, int64_t time) {
        Bytes unit = {0, 0, 0, 1, 0x09, 0xF0};          // access unit delimiter
        if (!sets_written) unit = unit + sps.write() + pps.write();
        sets_written = true;
        const size_t out = film.decode(unit + t.write(sps, pps), time);
        CHECK(film.good);
        return out;
    }
    static int64_t time(int64_t place) { return 1000 + 3003 * place; }
    size_t idr(int64_t place, int64_t at) {
        references = 0;
        begin = place;
        SliceText t = slice(SliceI + 5, place, true);
        t.idr = true;
        references = 1;
        return give(t, at);
    }
    size_t idr(int64_t place) { return idr(place, time(place)); }
    size_t picture(uint32_t kind, int64_t place, bool reference, int64_t at) {
        const SliceText t = slice(kind, place, reference);
        if (reference) ++references;
        return give(t, at);
    }
    size_t picture(uint32_t kind, int64_t place, bool reference) { return picture(kind, place, reference, time(place)); }
};

bool rising(const Film& film) {
    for (size_t i = 1; i < film.shown.size(); ++i)
        if (film.shown[i].time <= film.shown[i - 1].time) return false;
    return true;
}
}  // namespace

TEST_CASE(i_p_b_b) {
    Writer w;
    w.sps = with_reorder(1);
    CHECK_EQ(w.idr(0), 0u);
    CHECK_EQ(w.picture(SliceP, 3, true), 1u);           // the I picture: at most one waits
    CHECK_EQ(w.picture(SliceB, 1, false), 1u);
    CHECK_EQ(w.picture(SliceB, 2, false), 1u);
    CHECK_EQ(w.picture(SliceP, 6, true), 1u);
    CHECK_EQ(w.picture(SliceB + 5, 4, false), 1u);
    CHECK_EQ(w.picture(SliceB + 5, 5, false), 1u);
    CHECK_EQ(w.film.flush(), 1u);
    CHECK_EQ(w.film.flush(), 0u);
    CHECK(rising(w.film));
    CHECK((w.film.users() == std::vector<uint64_t>{0, 2, 3, 1, 5, 6, 4}));      // each with what came with it
    std::vector<uint32_t> types;
    for (const Shown& s : w.film.shown) types.push_back(s.type);
    CHECK((types == std::vector<uint32_t>{0, 2, 2, 1, 2, 2, 1}));
}

TEST_CASE(b_pictures_that_others_need) {
    Writer w;
    w.sps = with_reorder(2);
    const int places[] = {0, 4, 2, 1, 3, 8, 6, 5, 7};
    const size_t out[] = {0, 0, 1, 1, 1, 1, 1, 1, 1};
    CHECK_EQ(w.idr(0), out[0]);
    for (int i = 1; i < 9; ++i) CHECK_EQ(w.picture(places[i] % 4 ? SliceB : SliceP, places[i], places[i] % 2 == 0), out[i]);
    CHECK_EQ(w.film.flush(), 2u);
    CHECK(rising(w.film) && w.film.shown.size() == 9);
}

TEST_CASE(the_level_decides) {                          // the stream does not say how many wait: as many as the level has room for
    Writer w;
    w.sps.across = 80;
    w.sps.down = 45;
    w.sps.level = 31;
    size_t out = w.idr(0);
    for (int i = 1; i < 12; ++i) {
        out += w.picture(SliceP, i, true);
        CHECK_EQ(out, i < 5 ? 0u : size_t(i) - 4);
    }
    CHECK_EQ(w.film.flush(), 5u);
    CHECK(rising(w.film));
}

TEST_CASE(low_bits_wrap) {                              // four bits: the count begins again every eight pictures
    Writer w;
    w.sps = with_reorder(1);
    w.sps.order_bits = 4;
    w.idr(0);
    for (int i = 0; i < 40; ++i) {
        w.picture(SliceP, 3 * i + 3, true);
        w.picture(SliceB, 3 * i + 1, false);
        w.picture(SliceB, 3 * i + 2, false);
    }
    w.film.flush();
    CHECK(rising(w.film) && w.film.shown.size() == 121);
}

TEST_CASE(counts_from_frame_numbers) {
    Writer w;                                           // type 1: references are 4 apart, and what is no reference lies 2 before where it would be
    w.sps = with_reorder(1);
    w.sps.order_type = 1;
    w.sps.cycle = {4};
    w.sps.offset_other = -2;
    w.sps.offset_bottom = 1;
    w.idr(0);
    for (int i = 0; i < 40; ++i) {                      // frame_num has four bits and wraps
        w.picture(SliceP, 2 * i + 2, true, no_time);
        w.picture(SliceB, 2 * i + 1, false, no_time);
    }
    w.film.flush();
    std::vector<uint64_t> expected = {0};
    for (uint64_t i = 0; i < 40; ++i) {
        expected.push_back(2 * i + 2);
        expected.push_back(2 * i + 1);
    }
    CHECK(w.film.users() == expected);

    Writer deltas;                                      // the same with a longer cycle, and the slices correct what it does not foresee
    deltas.sps = with_reorder(1);
    deltas.sps.order_type = 1;
    deltas.sps.cycle = {4, 10};
    deltas.sps.offset_other = -2;
    deltas.idr(0);
    for (int i = 0; i < 20; ++i) {
        const int cycle = i / 2 * 14 + (i % 2 ? 14 : 4);       // where the sets put the reference
        SliceText p = deltas.slice(SliceP, 0, true), b = p;
        p.delta[0] = 4 * i + 4 - cycle;
        ++deltas.references;
        b = deltas.slice(SliceB, 0, false);
        b.delta[0] = 4 * i + 2 - (cycle - 2);
        deltas.give(p, no_time);
        deltas.give(b, no_time);
    }
    deltas.film.flush();
    expected.resize(41);
    CHECK(deltas.film.users() == expected);
}

TEST_CASE(shown_as_decoded) {                           // type 2: nothing waits
    Writer w;
    w.sps.order_type = 2;
    CHECK_EQ(w.idr(0), 1u);
    for (int i = 1; i < 40; ++i) CHECK_EQ(w.picture(SliceP, i, i % 2 == 0), 1u);
    CHECK_EQ(w.film.flush(), 0u);
    CHECK(rising(w.film));
}

TEST_CASE(a_new_beginning) {
    Writer w;
    w.sps = with_reorder(2);
    w.idr(0);
    w.picture(SliceP, 2, true);
    CHECK_EQ(w.idr(3), 2u);                             // its count is 0 again, and all before it are shown first
    w.picture(SliceP, 5, true);
    w.picture(SliceB, 4, false);
    CHECK_EQ(w.film.shown.size(), 3u);

    // Operation 5 does the same without an IDR picture; the ones before it have numbers and flags of their own.
    SliceText t = w.slice(SliceP, 6, true);
    t.operations = {1, 3, 2, 0, 3, 1, 0, 4, 2, 6, 1, 5};
    CHECK_EQ(w.give(t, Writer::time(6)), 2u);
    w.references = 0;                                   // it counts from there: this picture has place 0 and number 0
    w.begin = 6;
    ++w.references;
    w.picture(SliceP, 8, true);
    w.picture(SliceB, 7, false);
    w.picture(SliceP, 9, true);
    w.film.flush();
    CHECK(rising(w.film) && w.film.shown.size() == 9);
}

TEST_CASE(operation_5_behind_lists_and_weights) {      // everything that may stand between the count and the operations
    for (int kind : {SliceP, SliceB, SliceSP})
        for (int more = 0; more < 8; ++more) {
            Writer w;
            w.sps = with_reorder(4);
            w.pps.weighted = more & 1;
            w.pps.weighted_b = (more & 1) ? 1 : (more & 4) ? 2 : 0;
            w.pps.references[0] = 5;
            w.pps.references[1] = 2;
            w.pps.redundant = more & 2;
            w.pps.order_of_bottom = more & 4;
            if (more & 2) w.sps.profile = 244, w.sps.chroma = (more & 4) ? 0 : 3, w.sps.planes_apart = !(more & 4);
            w.idr(0);
            w.picture(SliceP, 1, true);
            SliceText t = w.slice(uint32_t(kind), 2, true);
            t.delta_bottom = 1;
            if (more & 4) t.references[0] = 7, t.references[1] = 3;
            if (more & 1) t.list_changes[0] = {0, 5, 1, 1000, 2, 0}, t.list_changes[1] = {2, 1};
            t.operations = {1, 0, 5};
            CHECK_EQ(w.give(t, Writer::time(2)), 2u);
        }
}

TEST_CASE(without_times) {                              // containers do not always give one
    Writer w;
    w.sps = with_reorder(2);
    w.idr(0, no_time);
    w.picture(SliceP, 3, true, 7);
    w.picture(SliceB, 1, false, no_time);
    w.picture(SliceB, 2, false, no_time);
    w.film.flush();
    CHECK((w.film.users() == std::vector<uint64_t>{0, 2, 3, 1}));
    CHECK((w.film.times() == std::vector<int64_t>{no_time, no_time, no_time, 7}));
}

TEST_CASE(without_counts) {                             // the picture set is missing, or two pictures say the same: then the times decide
    for (bool missing : {true, false}) {
        SpsText sps = with_reorder(1);
        PpsText pps;
        Film film(Codec::H264);
        const int places[] = {0, 3, 1, 2, 6, 4, 5};
        for (int place : places) {
            SliceText t;
            t.kind = place == 0 ? SliceI : place % 3 ? SliceB : SliceP;
            t.idr = place == 0;
            Bytes unit = t.write(sps, pps);
            if (place == 0) unit = (missing ? sps.write() : sps.write() + pps.write()) + unit;
            film.decode(unit, Writer::time(place));
            CHECK(film.good);
        }
        film.flush();
        CHECK(rising(film) && film.shown.size() == 7);
    }
    Film film(Codec::H264);                             // and without times as well, they stay as they came
    film.decode(SpsText().write() + SliceText().write(SpsText(), PpsText()), no_time);
    film.decode(SliceText().write(SpsText(), PpsText()), 5);
    film.decode(SliceText().write(SpsText(), PpsText()), no_time);
    film.flush();
    CHECK((film.users() == std::vector<uint64_t>{0, 1, 2}));
}

TEST_CASE(fields) {
    Writer w;
    w.sps = with_reorder(1);
    w.sps.frames_only = false;
    w.sps.down = 34;
    const auto field = [&](uint32_t kind, int64_t place, bool reference, bool bottom) {
        SliceText t = w.slice(kind, place, reference);
        t.field = true;
        t.bottom = bottom;
        t.order_low = (t.order_low + bottom) & 0xFF;
        return t;
    };
    // Each field in a unit of its own: one picture for the two, with the time of the first.
    SliceText first = field(SliceI, 0, true, false);
    first.idr = true;
    CHECK_EQ(w.give(first, Writer::time(0)), 0u);
    CHECK_EQ(w.give(field(SliceP, 0, true, true), Writer::time(0) + 1501), 0u);
    w.references = 1;
    CHECK_EQ(w.give(field(SliceP, 2, true, false), Writer::time(2)), 0u);       // not before its other half has come
    CHECK_EQ(w.give(field(SliceP, 2, true, true), Writer::time(2) + 1501), 1u);
    w.references = 2;
    CHECK_EQ(w.give(field(SliceB, 1, false, true), Writer::time(1)), 0u);       // the lower field first
    CHECK_EQ(w.give(field(SliceB, 1, false, false), Writer::time(1) + 1501), 1u);
    CHECK(w.film.shown.back().user == 4 && w.film.shown.back().type == 2);

    // Both in one unit.
    CHECK_EQ(w.film.decode(field(SliceP, 3, true, false).write(w.sps, w.pps) + field(SliceP, 3, true, true).write(w.sps, w.pps), Writer::time(3)), 1u);
    w.references = 3;
    // A frame between them, and a field that stays alone.
    CHECK_EQ(w.picture(SliceP, 4, true), 1u);
    CHECK_EQ(w.give(field(SliceP, 5, true, false), Writer::time(5)), 0u);
    ++w.references;
    CHECK_EQ(w.give(field(SliceP, 6, true, true), Writer::time(6)), 1u);        // another number: it is not the other half
    CHECK_EQ(w.give(field(SliceP, 6, true, true), Writer::time(7)), 1u);        // nor is one of the same side
    w.film.flush();
    CHECK(rising(w.film));
    CHECK_EQ(w.film.shown.size(), 8u);
}

TEST_CASE(slices_that_are_no_new_picture) {
    Writer w;
    w.sps = with_reorder(0);
    w.pps.redundant = true;
    w.idr(0);
    SliceText a = w.slice(SliceP, 1, true), b = a, spare = a;
    b.first = 300;
    b.kind = SliceI;
    spare.spare = 1;
    spare.kind = SliceB;
    const Bytes end = {0, 0, 1, 0x0A};                  // end of the sequence
    const Bytes unit = spare.write(w.sps, w.pps) + a.write(w.sps, w.pps) + b.write(w.sps, w.pps) + end;
    CHECK_EQ(w.film.decode(unit, Writer::time(1)), 1u);
    CHECK_EQ(w.film.shown.back().type, 1u);             // of the first slice that is not a spare one
    a.part = true;                                      // in data partitions
    CHECK_EQ(w.film.decode(a.write(w.sps, w.pps) + Bytes{0, 0, 1, 0x43, 0x99} + Bytes{0, 0, 1, 0x44, 0x99}, Writer::time(2)), 1u);
}

TEST_CASE(start_somewhere_else) {
    Writer w;
    w.sps = with_reorder(3);
    w.idr(0);
    w.picture(SliceP, 1, true);
    w.film.decoder->reset();
    CHECK_EQ(w.film.flush(), 0u);                       // what waited is gone
    w.references = 5;
    CHECK_EQ(w.picture(SliceI, 100, true), 0u);         // not an IDR picture, and without parameter sets: those of before still hold
    w.picture(SliceP, 102, true);
    w.picture(SliceB, 101, false);
    w.film.flush();
    CHECK(rising(w.film) && w.film.shown.size() == 3);
}

// Films with groups of any shape. The number of pictures that have to wait is counted here from the places; with it told, all come in order, and no later than it says.
TEST_CASE(any_order) {
    Random random;
    for (int round = 0; round < 300; ++round) {
        std::vector<int64_t> places = {0};
        std::vector<bool> beginnings = {true}, needed = {true};
        while (places.size() < 60) {
            const int64_t last = *std::max_element(places.begin(), places.end());
            if (random(8) == 0) {
                places.push_back(last + 1);
                beginnings.push_back(true);
                needed.push_back(true);
                continue;
            }
            std::vector<int64_t> group;                 // the last one first, the others in any order
            const int64_t length = 1 + random(6);
            for (int64_t i = 1; i < length; ++i) group.push_back(last + i);
            for (size_t i = group.size(); i > 1; --i) std::swap(group[i - 1], group[random(uint32_t(i))]);
            group.insert(group.begin(), last + length);
            for (int64_t place : group) {
                places.push_back(place);
                beginnings.push_back(false);
                needed.push_back(place == group[0] || random(3) != 0);          // the counts of the others are near enough to that of the last reference
            }
        }
        uint32_t waiting = 0;
        for (size_t i = 0; i < places.size(); ++i) {
            uint32_t before = 0;
            for (size_t j = 0; j < i; ++j) before += places[j] > places[i];
            waiting = std::max(waiting, before);
        }
        Writer w;
        w.sps = with_reorder(waiting);
        w.sps.order_bits = 6 + random(6);
        w.sps.frame_number_bits = 4 + random(4);
        size_t out = 0;
        for (size_t i = 0; i < places.size(); ++i) {
            out += beginnings[i] ? w.idr(places[i], no_time) : w.picture(random(5), places[i], needed[i], no_time);
            if (i >= waiting) CHECK(out >= i + 1 - waiting);
        }
        w.film.flush();
        std::vector<int64_t> shown;
        for (const Shown& s : w.film.shown) shown.push_back(places[size_t(s.user)]);
        CHECK_EQ(shown.size(), places.size());
        CHECK(std::is_sorted(shown.begin(), shown.end()));
    }
}

TEST_MAIN_BEGIN
RUN(i_p_b_b);
RUN(b_pictures_that_others_need);
RUN(the_level_decides);
RUN(low_bits_wrap);
RUN(counts_from_frame_numbers);
RUN(shown_as_decoded);
RUN(a_new_beginning);
RUN(operation_5_behind_lists_and_weights);
RUN(without_times);
RUN(without_counts);
RUN(fields);
RUN(slices_that_are_no_new_picture);
RUN(start_somewhere_else);
RUN(any_order);
TEST_MAIN_END
