// Sequence parameter sets: every field that moves what comes after it, sets of a real encoder, and damage.
#include "edge.hpp"
#include "h264/parameter_sets.hpp"
#include "h264_text.hpp"

using namespace nue::legacy::host_video;

namespace {
StreamInfo read(const Bytes& stream) {
    StreamInfo info;
    CHECK(read_h264(stream, info));
    return info;
}
StreamInfo read(const SpsText& text) { return read(text.write()); }
bool good(const SpsText& text) {
    StreamInfo info;
    return read_h264(text.write(), info);
}
bool shows(const StreamInfo& i, uint32_t left, uint32_t top, uint32_t width, uint32_t height) {
    return i.crop_left == left && i.crop_top == top && i.crop_width == width && i.crop_height == height;
}

// The lists a stream may have: the standard's own (one number that gives 0), one that is not there, a full one, one that stops, one that goes over 255.
std::vector<std::vector<int32_t>> lists(size_t count) {
    std::vector<std::vector<int32_t>> all = {{-8}, {}, std::vector<int32_t>(16, 1), {4, -12}, {}, {}};
    for (int i = 0; i < 16; ++i) all[4].push_back((i & 1) ? 100 : -100);
    while (all.size() < count) {
        std::vector<int32_t> large;
        for (int i = 0; i < 64; ++i) large.push_back((all.size() & 1) ? 2 : -3 + i % 7);
        all.push_back(large);
    }
    return all;
}
}  // namespace

TEST_CASE(of_an_encoder) {
    // Not made by the kit of these tests: sets as they lie in the files of common encoders. A second reader, in another language, says the same of them.
    const Bytes hd = {0, 0, 0, 1, 0x67, 0x64, 0x00, 0x1F, 0xAC, 0xD9, 0x40, 0x50, 0x05, 0xBB, 0x01, 0x10, 0x00, 0x00, 0x03, 0x00, 0x10, 0x00, 0x00, 0x03, 0x03, 0x20, 0xF1, 0x83, 0x19, 0x60};
    StreamInfo i = read(hd);
    CHECK(i.width == 1280 && i.height == 720 && shows(i, 0, 0, 1280, 720));
    CHECK(i.profile == 100 && i.level == 31 && i.reference_frames == 4 && i.reorder_frames == 2 && !i.interlaced);
    CHECK(i.rate_numerator == 25 && i.rate_denominator == 1 && !i.fixed_rate && i.sample_width == 1 && i.sample_height == 1);

    const Bytes full_hd = {0, 0, 0, 1, 0x67, 0x64, 0x00, 0x28, 0xAC, 0xD9, 0x40, 0x78, 0x02, 0x27, 0xE5, 0xC0, 0x44, 0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x00, 0x03, 0x00, 0xF0, 0x3C, 0x60, 0xC6, 0x58};
    i = read(full_hd);
    CHECK(i.width == 1920 && i.height == 1088 && shows(i, 0, 0, 1920, 1080));
    CHECK(i.level == 40 && i.rate_numerator == 30 && i.rate_denominator == 1 && i.reorder_frames == 2);

    const Bytes colours = {0, 0, 1, 0x67, 0x4D, 0x40, 0x1F, 0xE8, 0x80, 0x28, 0x02, 0xDD, 0x80, 0xB5, 0x01, 0x01, 0x01, 0x40, 0x00, 0x00, 0x03, 0x00, 0x40, 0x00, 0x00, 0x0C, 0x03, 0xC6, 0x0C, 0x44, 0x80};
    i = read(colours);
    CHECK(i.profile == 77 && i.width == 1280 && i.height == 720 && i.rate_numerator == 24 && i.rate_denominator == 1);
    CHECK(i.colour_primaries == 1 && i.transfer == 1 && i.matrix == 1 && !i.full_range && i.reorder_frames == 1 && i.reference_frames == 3);

    const Bytes baseline = {0, 0, 0, 1, 0x67, 0x42, 0x00, 0x0A, 0xF8, 0x41, 0xA2, 0, 0, 0, 1, 0x68, 0xCE, 0x38, 0x80};
    i = read(baseline);
    CHECK(i.profile == 66 && i.level == 10 && i.width == 128 && i.height == 96 && i.reference_frames == 0);
    CHECK(i.rate_numerator == 0 && i.rate_denominator == 0 && i.sample_width == 0 && i.matrix == 2);
    CHECK_EQ(i.reorder_frames, 8u);                      // 396 / 48: the stream does not say, and the level has room for eight
}

TEST_CASE(sizes) {
    SpsText s;
    StreamInfo i = read(s);
    CHECK(i.width == 1920 && i.height == 1088 && shows(i, 0, 0, 1920, 1088) && !i.interlaced);
    s.crop = {0, 0, 0, 4};                            // in chroma samples
    CHECK(shows(read(s), 0, 0, 1920, 1080));
    s.crop = {3, 5, 7, 9};
    CHECK(shows(read(s), 6, 14, 1920 - 16, 1088 - 32));
    s.frames_only = false;                              // the same picture as fields: half the height is written, and a crop of 1 is 4 lines
    s.down = 34;
    s.crop = {0, 0, 0, 2};
    for (bool adaptive : {false, true}) {
        s.adaptive = adaptive;
        i = read(s);
        CHECK(i.width == 1920 && i.height == 1088 && shows(i, 0, 0, 1920, 1080) && i.interlaced);
    }
    s = SpsText();
    s.across = 1;
    s.down = 1;
    i = read(s);
    CHECK(i.width == 16 && i.height == 16);
    s.across = 1055;
    s.down = 132;
    CHECK_EQ(read(s).width, 16880u);
}

TEST_CASE(crop_by_chroma) {
    SpsText s;
    s.profile = 244;
    s.crop = {1, 2, 3, 4};
    const uint32_t units[4][2] = {{1, 1}, {2, 2}, {2, 1}, {1, 1}};
    for (uint32_t chroma = 0; chroma < 4; ++chroma)
        for (bool fields : {false, true}) {
            s.chroma = chroma;
            s.frames_only = !fields;
            s.down = fields ? 34 : 68;
            const uint32_t x = units[chroma][0], y = units[chroma][1] * (fields ? 2 : 1);
            CHECK(shows(read(s), x, 3 * y, 1920 - 3 * x, 1088 - 7 * y));
        }
    s.chroma = 3;
    s.planes_apart = true;
    s.luma_bits = 14;
    s.chroma_bits = 9;
    CHECK(shows(read(s), 1, 6, 1920 - 3, 1088 - 14));
}

TEST_CASE(scaling_lists) {
    SpsText s;
    s.crop = {0, 0, 0, 4};
    s.lists = lists(8);
    s.references = 3;
    StreamInfo i = read(s);
    CHECK(i.width == 1920 && i.crop_height == 1080 && i.reference_frames == 3);
    s.profile = 244;                                    // 4:4:4 has four more large lists
    s.chroma = 3;
    s.crop = {0, 0, 0, 8};
    s.lists = lists(12);
    i = read(s);
    CHECK(i.width == 1920 && i.crop_height == 1080 && i.reference_frames == 3);
    s.lists[2][5] = 128;                                // a step is a signed byte
    CHECK(!good(s));
    s.lists[2][5] = -129;
    CHECK(!good(s));
}

TEST_CASE(orders) {
    SpsText s;
    s.order_type = 1;
    s.cycle = {5, -1000000, INT32_MAX, 0};
    s.offset_other = -7;
    s.offset_bottom = 1;
    CHECK_EQ(read(s).height, 1088u);
    h264::Sps set;
    const Bytes unit = s.write();
    CHECK(h264::read_sps(std::span(unit).subspan(5), set));
    CHECK(set.cycle == s.cycle && set.offset_other == -7 && set.offset_bottom == 1 && !set.no_order_deltas);
    s.cycle.assign(255, 3);
    CHECK(good(s));
    s.cycle.assign(256, 3);
    CHECK(!good(s));
    s.order_type = 2;
    CHECK_EQ(read(s).reorder_frames, 0u);
    s.order_type = 0;
    s.order_bits = 16;
    s.frame_number_bits = 16;
    CHECK(good(s));
}

TEST_CASE(timing_and_colours) {
    SpsText s;
    VuiText v;
    v.timing = true;
    v.units = 1001;
    v.scale = 60000;
    v.fixed = true;
    s.vui = v;
    StreamInfo i = read(s);
    CHECK(i.rate_numerator == 30000 && i.rate_denominator == 1001 && i.fixed_rate);
    s.vui->units = 0;                                   // forbidden, and seen: no rate is said then
    i = read(s);
    CHECK(i.rate_numerator == 0 && i.rate_denominator == 0);
    s.vui->units = 0x80000000;                          // twice this does not fit in 32 bits
    s.vui->scale = 0x80000000;
    i = read(s);
    CHECK(i.rate_numerator == 1 && i.rate_denominator == 2);

    // Everything there is, so that the last fields are only right if all before them were read at their length.
    v.shape = 255;
    v.shape_width = 640;
    v.shape_height = 330;
    v.overscan = v.signal = v.full_range = v.colours = v.chroma_place = v.restriction = true;
    v.primaries = 5;
    v.transfer = 4;
    v.matrix = 6;
    v.nal_buffers = 3;
    v.vcl_buffers = 32;
    v.reorder = 3;
    v.buffering = 5;
    s.vui = v;
    i = read(s);
    CHECK(i.sample_width == 64 && i.sample_height == 33 && i.colour_primaries == 5 && i.transfer == 4 && i.matrix == 6 && i.full_range);
    CHECK(i.rate_numerator == 30000 && i.reorder_frames == 3);
    for (uint32_t buffers : {0u, 1u}) {
        s.vui->nal_buffers = buffers;
        s.vui->vcl_buffers = 1 - buffers;
        CHECK_EQ(read(s).reorder_frames, 3u);
    }
    s.vui->shape = 14;
    i = read(s);
    CHECK(i.sample_width == 4 && i.sample_height == 3);
    s.vui->shape = 13;
    i = read(s);
    CHECK(i.sample_width == 160 && i.sample_height == 99);
    s.vui->shape = 17;                                  // reserved
    i = read(s);
    CHECK(i.sample_width == 0 && i.sample_height == 0 && i.reorder_frames == 3);
    s.vui->reorder = 17;
    CHECK(!good(s));
}

TEST_CASE(waiting_pictures) {
    SpsText s;                                          // 8160 macroblocks: 32768 / 8160 is 4
    CHECK_EQ(read(s).reorder_frames, 4u);
    s.level = 51;
    CHECK_EQ(read(s).reorder_frames, 16u);               // 22 have room, 16 is the most
    s.across = 256;
    s.down = 144;
    CHECK_EQ(read(s).reorder_frames, 5u);
    s = SpsText();
    s.across = 45;
    s.down = 36;
    const uint32_t rooms[][2] = {{9, 4}, {10, 4}, {11, 4}, {12, 4}, {13, 4}, {20, 4}, {21, 4}, {22, 5}, {30, 5}, {31, 11}, {32, 12}, {40, 16}, {62, 16}, {99, 16}};
    for (const auto& [level, waiting] : rooms) {        // 1620 macroblocks. A level too low for the picture still has to hold the references
        s.level = level;
        CHECK_EQ(read(s).reorder_frames, waiting);
    }
    s = SpsText();
    s.across = 11;                                      // 176x144, 99 macroblocks: 1.1 has room for 9, and 1b, which Main writes as 1.1 with a flag, for 4
    s.down = 9;
    s.profile = 77;
    s.level = 11;
    s.references = 1;
    CHECK_EQ(read(s).reorder_frames, 9u);
    s.constraints = 0x10;
    CHECK_EQ(read(s).reorder_frames, 4u);
    s.profile = 100;                                    // the same flag says "only I pictures" here
    CHECK_EQ(read(s).reorder_frames, 0u);
}

TEST_CASE(damage) {
    SpsText s;
    s.id = 31;
    CHECK(good(s));
    s.id = 32;
    CHECK(!good(s));
    s = SpsText();
    s.references = 16;
    CHECK(good(s));
    s.references = 17;
    CHECK(!good(s));
    s = SpsText();
    s.across = 1056;                                    // wider than any level
    CHECK(!good(s));
    s.across = 1000;
    s.down = 140;                                       // more macroblocks than any level
    CHECK(!good(s));
    s = SpsText();
    s.crop = {480, 480, 0, 0};                        // nothing would be left
    CHECK(!good(s));
    s.crop = {480, 479, 0, 0};
    CHECK_EQ(read(s).crop_width, 2u);
    s.crop = {0xFFFFFFFE, 0xFFFFFFFE, 0xFFFFFFFE, 0xFFFFFFFE};
    CHECK(!good(s));
    s = SpsText();
    s.luma_bits = 15;
    CHECK(!good(s));

    StreamInfo untouched;
    untouched.width = 123;
    Bytes broken = SpsText().write();
    broken[4] |= 0x80;                                  // a bit that is never set
    CHECK(!read_h264(broken, untouched));
    CHECK(!read_h264(PpsText().write(), untouched));
    CHECK(!read_h264({}, untouched));
    CHECK_EQ(untouched.width, 123u);
}

TEST_CASE(the_first_set) {
    SpsText first, second;
    second.id = 1;
    second.across = 45;
    const Bytes delimiter = {0, 0, 0, 1, 0x09, 0xF0}, other_view = {0, 0, 1, 0x6F, 0x64, 0x00, 0x28, 0xAC};       // 15 is the set of another view
    CHECK_EQ(read(delimiter + PpsText().write() + other_view + first.write() + second.write()).width, 1920u);
    CHECK_EQ(read(delimiter + second.write() + first.write()).width, 720u);
}

TEST_CASE(cut) {
    Edge edge(4096);
    SpsText s;
    s.lists = lists(8);
    s.crop = {0, 0, 0, 4};
    VuiText v;
    v.shape = 255;                                      // with zeros, so that there are escapes to be cut
    v.shape_width = v.shape_height = 256;
    v.timing = v.restriction = v.signal = v.colours = true;
    v.units = 1;
    v.scale = 50;
    v.nal_buffers = v.vcl_buffers = 2;
    s.vui = v;
    for (int kind = 0; kind < 3; ++kind) {
        if (kind == 1) s.order_type = 1, s.cycle = {1, 0, 0, 2};
        if (kind == 2) s.vui.reset(), s.lists.clear();
        const Bytes set = s.write(), stream = set + PpsText().write();
        StreamInfo info;
        for (size_t length = 0; length <= stream.size(); ++length) {
            const bool whole = length >= set.size();
            info.width = 7;
            CHECK_EQ(read_h264(edge.put(std::span(stream).first(length)), info), whole);
            CHECK_EQ(info.width, whole ? 1920u : 7u);
            unit_type(Codec::H264, edge.put(std::span(stream).first(length)));
            // Cut, and something follows: the zero before the next start code is not a part of it.
            if (!whole && length > 5) CHECK(!read_h264(Bytes(stream.begin(), stream.begin() + ptrdiff_t(length)) + PpsText().write(), info));
        }
    }
}

TEST_CASE(noise) {
    Edge edge(4096);
    Random random;
    SpsText s;
    s.lists = lists(8);
    VuiText v;
    v.timing = v.restriction = true;
    v.units = 1;
    v.scale = 50;
    v.nal_buffers = 32;
    s.vui = v;
    const Bytes set = s.write();
    int survived = 0;
    for (int round = 0; round < 20000; ++round) {
        Bytes damaged = set;
        for (uint32_t i = random(4) + 1; i > 0; --i) damaged[5 + random(uint32_t(damaged.size()) - 5)] ^= uint8_t(1u << random(8));
        damaged.resize(damaged.size() - random(3));
        StreamInfo i;
        if (!read_h264(edge.put(damaged), i)) continue;
        ++survived;
        CHECK(i.width != 0 && i.height != 0 && i.width <= 16880 && uint64_t(i.width) * i.height <= 139264ull * 256);
        CHECK(i.crop_width != 0 && i.crop_height != 0 && i.crop_left + i.crop_width <= i.width && i.crop_top + i.crop_height <= i.height);
        CHECK(i.reference_frames <= 16 && i.reorder_frames <= 16 && (i.rate_numerator == 0) == (i.rate_denominator == 0));
    }
    std::printf("  %d of 20000 damaged sets could still be read\n", survived);
    CHECK(survived > 0 && survived < 20000);
}

TEST_MAIN_BEGIN
RUN(of_an_encoder);
RUN(sizes);
RUN(crop_by_chroma);
RUN(scaling_lists);
RUN(orders);
RUN(timing_and_colours);
RUN(waiting_pictures);
RUN(damage);
RUN(the_first_set);
RUN(cut);
RUN(noise);
TEST_MAIN_END
