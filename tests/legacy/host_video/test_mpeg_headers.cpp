// Sequence headers of MPEG-1 and MPEG-2, video object layers of MPEG-4.
#include "edge.hpp"
#include "mpeg_text.hpp"
#include "nue_legacy/host_video/decoder.hpp"

using namespace nue::legacy::host_video;

namespace {
StreamInfo read(const SequenceText& text) {
    StreamInfo info;
    CHECK(read_mpeg2(text.write(), info));
    return info;
}
StreamInfo read(const LayerText& text) {
    StreamInfo info;
    CHECK(read_mpeg4(text.write(), info));
    return info;
}
bool good(const SequenceText& text) {
    StreamInfo info;
    return read_mpeg2(text.write(), info);
}
bool good(const LayerText& text) {
    StreamInfo info;
    return read_mpeg4(text.write(), info);
}
}  // namespace

TEST_CASE(sizes) {
    SequenceText s;
    StreamInfo i = read(s);
    CHECK(i.width == 720 && i.height == 576 && i.crop_width == 720 && i.crop_height == 576 && i.crop_left == 0 && i.crop_top == 0);
    CHECK(i.profile == 4 && i.level == 8 && i.interlaced && i.reorder_frames == 1 && i.reference_frames == 2);
    CHECK(i.rate_numerator == 25 && i.rate_denominator == 1);
    s.width = 1920;
    s.height = 1080;                                    // 1088 lines are in the stream
    i = read(s);
    CHECK(i.width == 1920 && i.height == 1088 && i.crop_width == 1920 && i.crop_height == 1080);
    s.width = 1441;
    s.height = 720;                                     // fields: 720 lines need 46 rows of macroblocks, not 45
    CHECK(read(s).width == 1456 && read(s).height == 736);
    s.progressive = true;
    CHECK(read(s).height == 720 && !read(s).interlaced);
    s.width = 4096;                                     // over 12 bits: the extension has two more
    s.height = 4100;
    i = read(s);
    CHECK(i.width == 4096 && i.crop_height == 4100 && i.height == 4112);
    s = SequenceText();
    s.intra_matrix = true;
    CHECK_EQ(read(s).level, 8u);
    s.other_matrix = true;
    CHECK_EQ(read(s).level, 8u);
    s.intra_matrix = false;
    s.low_delay = true;
    i = read(s);
    CHECK(i.level == 8 && i.reorder_frames == 0 && i.reference_frames == 1);
}

TEST_CASE(rates_and_shapes) {
    const uint32_t rates[9][2] = {{0, 0}, {24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}};
    SequenceText s;
    for (uint32_t code = 1; code < 9; ++code) {
        s.rate = code;
        const StreamInfo i = read(s);
        CHECK(i.rate_numerator == rates[code][0] && i.rate_denominator == rates[code][1]);
    }
    s.times = 1;                                        // 60 * 2 / 5
    s.over = 4;
    StreamInfo i = read(s);
    CHECK(i.rate_numerator == 24 && i.rate_denominator == 1);
    s.rate = 9;                                         // reserved: nothing is said
    i = read(s);
    CHECK(i.rate_numerator == 0 && i.rate_denominator == 0);

    s = SequenceText();                                 // 4:3 in 720x576
    i = read(s);
    CHECK(i.sample_width == 16 && i.sample_height == 15);
    s.aspect = 3;
    s.height = 480;
    i = read(s);
    CHECK(i.sample_width == 32 && i.sample_height == 27);
    s.aspect = 1;
    i = read(s);
    CHECK(i.sample_width == 1 && i.sample_height == 1);
    s.aspect = 2;
    s.display = s.colours = true;                       // the shape is that of the part that is seen
    s.seen_width = 704;
    s.seen_height = 480;
    i = read(s);
    CHECK(i.sample_width == 10 && i.sample_height == 11 && i.crop_width == 720);
    CHECK(i.colour_primaries == 5 && i.transfer == 4 && i.matrix == 5);
    s.colours = false;
    i = read(s);
    CHECK(i.sample_width == 10 && i.matrix == 2);
}

TEST_CASE(mpeg1) {
    SequenceText s;
    s.extended = false;
    s.width = 352;
    s.height = 240;
    s.aspect = 12;
    s.rate = 4;
    StreamInfo i;
    const Bytes group = section(0xB8, {0, 8, 0, 0});
    CHECK(read_mpeg2(s.write() + group, i));
    CHECK(i.width == 352 && i.height == 240 && !i.interlaced && i.profile == 0 && i.rate_numerator == 30000 && i.reorder_frames == 1);
    CHECK(i.sample_width == 0);                         // the numbers of MPEG-1 mean something else, and are not read
    CHECK(read_mpeg2(s.write() + section(0xB2, {1, 2}) + group, i));
    CHECK(!read_mpeg2(s.write(), i));                   // nothing follows: it may be the beginning of MPEG-2
}

TEST_CASE(damaged) {
    SequenceText s;
    for (uint32_t* field : {&s.width, &s.height, &s.aspect, &s.rate, &s.chroma}) {
        const uint32_t was = *field;
        *field = 0;
        CHECK(!good(s));
        *field = was;
        CHECK(good(s));
    }
    s.marker = false;
    CHECK(!good(s));
    s = SequenceText();
    s.width = s.height = 16383;                         // more than any level of any codec
    CHECK(!good(s));
    StreamInfo untouched;
    untouched.width = 5;
    CHECK(!read_mpeg2({}, untouched));
    CHECK(!read_mpeg2(mpeg_picture(PictureI, 0), untouched));
    CHECK(!read_mpeg2(s.header() + section(0xB5, {0x80, 0, 0, 0, 0, 0}), untouched));   // another extension stands where the sequence's has to be
    CHECK_EQ(untouched.width, 5u);
}

TEST_CASE(cut) {
    Edge edge(4096);
    for (bool matrices : {false, true}) {
        SequenceText s;
        s.intra_matrix = s.other_matrix = matrices;
        s.display = s.colours = true;
        const Bytes stream = Bytes{0, 0, 0} + s.write() + mpeg_picture(PictureI, 0);
        const size_t needed = 3 + s.header().size() + s.extension().size(), all = 3 + s.write().size();
        for (size_t length = 0; length <= stream.size(); ++length) {
            StreamInfo i;
            CHECK_EQ(read_mpeg2(edge.put(std::span(stream).first(length)), i), length >= needed);
            if (length >= needed) CHECK_EQ(i.matrix, length >= all ? 5u : 2u);
            unit_type(Codec::Mpeg2, edge.put(std::span(stream).first(length)));
        }
    }
}

TEST_CASE(layers) {
    LayerText l;
    StreamInfo i = read(l);
    CHECK(i.width == 640 && i.height == 480 && i.crop_width == 640 && i.crop_height == 480 && i.profile == 17 && !i.interlaced);
    CHECK(i.sample_width == 1 && i.sample_height == 1 && i.rate_numerator == 0 && !i.fixed_rate);
    CHECK_EQ(i.reorder_frames, 1u);                     // it does not say that there are no B pictures
    l.versioned = l.interlaced = l.buffers = true;
    l.low_delay = 1;
    l.aspect = 15;
    l.aspect_width = 20;
    l.aspect_height = 10;
    l.ticks = 30000;
    l.each = 1001;
    l.each_bits = 15;
    l.width = 1279;
    l.height = 718;
    i = read(l);
    CHECK(i.crop_width == 1279 && i.crop_height == 718 && i.width == 1280 && i.height == 720 && i.interlaced);
    CHECK(i.sample_width == 2 && i.sample_height == 1 && i.rate_numerator == 30000 && i.rate_denominator == 1001 && i.fixed_rate && i.reorder_frames == 0);
    l.low_delay = 0;
    l.ticks = 32;                                       // the largest number is 31: five bits, not six
    l.each = 2;
    l.each_bits = 5;
    i = read(l);
    CHECK(i.crop_width == 1279 && i.rate_numerator == 16 && i.rate_denominator == 1 && i.reorder_frames == 1);
    l.ticks = 1;                                        // one bit, though there is nothing to tell apart
    l.each = 1;
    l.each_bits = 1;
    CHECK_EQ(read(l).crop_width, 1279u);

    l = LayerText();
    l.shape = 1;
    CHECK(!good(l));
    l = LayerText();
    l.ticks = 0;
    CHECK(!good(l));
    l = LayerText();
    l.height = 0;
    CHECK(!good(l));
    l.width = l.height = 8191;
    CHECK(!good(l));

    Edge edge(4096);
    const Bytes stream = Bytes{0, 0, 1, 0xB0, 0xF5, 0, 0, 1, 0} + LayerText().write() + mpeg4_picture(PlaneI);
    size_t first = 0;
    for (size_t length = 0; length <= stream.size(); ++length) {
        const bool read = read_mpeg4(edge.put(std::span(stream).first(length)), i);
        if (read && first == 0) first = length;
        CHECK_EQ(read, first != 0);
        if (read) CHECK_EQ(i.height, 480u);
        unit_type(Codec::DivX, edge.put(std::span(stream).first(length)));
    }
    CHECK_EQ(first, 9u + 4 + 9);                        // 66 bits of the layer are read
}

TEST_CASE(noise) {
    Edge edge(4096);
    Random random;
    SequenceText s;
    s.display = s.colours = true;
    const Bytes streams[2] = {s.write() + mpeg_picture(PictureP, 3), LayerText().write() + mpeg4_picture(PlaneB)};
    for (int round = 0; round < 20000; ++round) {
        const bool four = round & 1;
        Bytes damaged = streams[four];
        for (uint32_t i = random(5) + 1; i > 0; --i) damaged[random(uint32_t(damaged.size()))] ^= uint8_t(1u << random(8));
        const std::span<const uint8_t> bytes = edge.put(damaged);
        StreamInfo i;
        unit_type(four ? Codec::DivX : Codec::Mpeg2, bytes);
        if (!(four ? read_mpeg4(bytes, i) : read_mpeg2(bytes, i))) continue;
        CHECK(i.crop_width != 0 && i.crop_height != 0 && i.crop_width <= i.width && i.crop_height <= i.height && uint64_t(i.width) * i.height <= 139264ull * 256);
    }
}

TEST_MAIN_BEGIN
RUN(sizes);
RUN(rates_and_shapes);
RUN(mpeg1);
RUN(damaged);
RUN(cut);
RUN(layers);
RUN(noise);
TEST_MAIN_END
