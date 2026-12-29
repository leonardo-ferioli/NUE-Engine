// The first-run windows, read as the rectangles of their layout: no window, no graphics card.
#include "nue_bootui/bootui.h"

#include "canvas.hpp"       // src/bootui: the letters of the dot matrix
#include "nue_test.h"
#include "tables.hpp"

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace {

struct Built {
    std::vector<nue_bootui_quad> quads;
    nue_bootui_metrics m{};
    nue_result result = NUE_OK;
};

nue_bootui_window window(uint32_t kind, const char* title) {
    nue_bootui_window w{};
    w.struct_size = sizeof w;
    w.kind = kind;
    w.game = "NEED FOR SPEED UNDERGROUND 2";
    w.title = title;
    return w;
}

// One frame of `w` from a fresh object, long after its title appeared unless `age` says otherwise.
Built build(const nue_bootui_window& w, int width, int height, double age = 100.0, const char* device = nullptr, uint32_t scale = 0) {
    Built b;
    nue_bootui_desc d{};
    d.struct_size = sizeof d;
    d.device = device;
    d.scale = scale;
    nue_bootui ui = nullptr;
    CHECK_EQ(nue_bootui_create(&d, &ui), NUE_OK);
    uint32_t count = 0;
    // The title is new at the first frame: build one at time 0, then the one that is looked at.
    CHECK_EQ(nue_bootui_build(ui, &w, width, height, 0.0, nullptr, 0, &count), count ? NUE_ERR_BUFFER_TOO_SMALL : NUE_OK);
    b.result = nue_bootui_build(ui, &w, width, height, age, nullptr, 0, &count);
    b.quads.resize(count);
    if (count) b.result = nue_bootui_build(ui, &w, width, height, age, b.quads.data(), count, &count);
    b.m.struct_size = sizeof b.m;
    CHECK_EQ(nue_bootui_get_metrics(ui, &b.m), NUE_OK);
    nue_bootui_destroy(ui);
    return b;
}

bool inside(const nue_bootui_quad& q, float x, float y, float w, float h) { return q.x >= x && q.y >= y && q.x + q.w <= x + w && q.y + q.h <= y + h; }

int count_colour(const Built& b, uint32_t rgba, float x, float y, float w, float h) {
    int n = 0;
    for (const nue_bootui_quad& q : b.quads) n += (q.rgba == rgba && inside(q, x, y, w, h)) ? 1 : 0;
    return n;
}

}  // namespace

TEST_CASE(the_three_kinds_are_the_same_box) {
    nue_bootui_window message = window(NUE_BOOTUI_MESSAGE, "DROP YOUR GAME FILES");
    message.line_a = "DOCUMENTS \\ NUE RECOMP \\ NEED FOR SPEED UNDERGROUND 2";
    nue_bootui_window loading = window(NUE_BOOTUI_LOADING, "RECOMPILING TEXTURES");
    loading.progress = 0.37f;
    loading.line_b = "TEXTURE 2,264 OF 6,119";
    loading.line_b_end = "CARS/SKYLINE/TEXTURES.BIN";
    nue_bootui_window error;
    CHECK_EQ(nue_bootui_error_window(NUE_BOOTUI_ERROR_DISK_FULL, "NEED 4.2 GB // FREE 1.3 GB", &error), NUE_OK);
    error.game = message.game;

    const Built a = build(message, 1280, 720), b = build(loading, 1280, 720), c = build(error, 1280, 720);
    for (const Built* x : {&a, &b, &c}) {
        CHECK_EQ(x->result, NUE_OK);
        CHECK_EQ(x->m.scale, 1u);
        CHECK(!x->m.narrow);
        CHECK_NEAR(x->m.box_x, 360.0, 0.01);         // the sample that was approved: 560 x 180 in the middle of 1280 x 720
        CHECK_NEAR(x->m.box_y, 278.0, 0.01);
        CHECK_NEAR(x->m.box_w, 560.0, 0.01);
        CHECK_NEAR(x->m.box_h, 180.0, 0.01);
        CHECK_NEAR(x->m.title_x, 390.0, 0.01);
        CHECK_NEAR(x->m.title_y, 336.0, 0.01);
        CHECK_EQ(x->m.title_lines, 1u);
        CHECK_EQ(x->m.quads, uint32_t(x->quads.size()));
    }
    CHECK_EQ(b.m.bar_cells, 33u);
    CHECK_EQ(a.m.bar_cells, 0u);
    CHECK_EQ(c.m.bar_cells, 0u);
}

TEST_CASE(the_scale_follows_the_frame_and_nothing_leaves_it) {
    struct Case { int w, h; uint32_t scale; bool narrow; };
    const Case cases[] = {{1280, 720, 1, false}, {1920, 1080, 2, false}, {2560, 1440, 2, false}, {3840, 2160, 4, false}, {2400, 1080, 2, false},
                          {800, 600, 1, false},  {480, 320, 1, true},    {1080, 2400, 3, true},  {720, 1280, 2, true},   {1179, 2556, 3, true}};
    nue_bootui_window loading = window(NUE_BOOTUI_LOADING, "RECOMPILING TEXTURES");
    loading.progress = 0.5f;
    loading.line_b = "TEXTURE 3,060 OF 6,119";
    loading.line_b_end = "TRACKS/ROUTEL4RA/STREAML4RA.BUN";
    nue_bootui_window error;
    nue_bootui_error_window(NUE_BOOTUI_ERROR_MISSING_FILES, "SCAN 1435/1847 // 412 FILES NOT FOUND", &error);
    error.game = loading.game;
    for (const Case& k : cases) {
        for (const nue_bootui_window* w : {&loading, &error}) {
            // also in the moment the title is new, when its rows tear sideways
            for (double age : {0.04, 100.0}) {
                const Built b = build(*w, k.w, k.h, age, "WINDOWS ARM64  \xc2\xb7  ADRENO X1-85  \xc2\xb7  VULKAN 1.3");
                CHECK_EQ(b.result, NUE_OK);
                CHECK_EQ(b.m.scale, k.scale);
                CHECK_EQ(bool(b.m.narrow), k.narrow);
                CHECK(b.m.box_x >= 0.0f && b.m.box_y >= 0.0f && b.m.box_x + b.m.box_w <= float(k.w) && b.m.box_y + b.m.box_h <= float(k.h));
                int outside = 0;
                for (const nue_bootui_quad& q : b.quads) outside += inside(q, 0.0f, 0.0f, float(k.w), float(k.h)) ? 0 : 1;
                CHECK_EQ(outside, 0);
                CHECK(!b.quads.empty() && b.quads[0].w == float(k.w) && b.quads[0].h == float(k.h));     // the ground covers the whole frame
            }
        }
    }
    // A scale asked for is the one used.
    CHECK_EQ(build(loading, 1280, 720, 100.0, nullptr, 2).m.scale, 2u);
}

TEST_CASE(the_bar_lights_cell_by_cell) {
    nue_bootui_window w = window(NUE_BOOTUI_LOADING, "RECOMPILING TEXTURES");
    struct Case { float progress; uint32_t lit; };
    const Case cases[] = {{0.0f, 0}, {0.5f, 16}, {0.999f, 32}, {1.0f, 33}, {7.0f, 33}, {-3.0f, 0}, {std::numeric_limits<float>::quiet_NaN(), 0}};
    for (const Case& k : cases) {
        w.progress = k.progress;
        const Built b = build(w, 1280, 720);
        CHECK_EQ(b.m.bar_cells, 33u);
        CHECK_EQ(b.m.bar_lit, k.lit);
    }
}

TEST_CASE(long_texts_wrap_and_the_box_grows) {
    nue_bootui_window w = window(NUE_BOOTUI_MESSAGE, "DROP YOUR GAME FILES IN THE FOLDER OF THIS GAME");
    w.line_a = "DOCUMENTS \\ NUE RECOMP \\ NEED FOR SPEED UNDERGROUND 2 \\ AND A VERY LONG TAIL THAT DOES NOT FIT IN ONE LINE OF THE WINDOW";
    const Built wide = build(w, 1280, 720), tall = build(w, 1080, 2400);
    CHECK(wide.m.title_lines >= 2);
    CHECK(wide.m.line_a_lines >= 2);
    CHECK(wide.m.box_h > 180.0f);
    CHECK_NEAR(wide.m.box_w, 560.0, 0.01);
    CHECK(tall.m.title_lines > wide.m.title_lines);
    CHECK(tall.m.box_x >= 0.0f && tall.m.box_x + tall.m.box_w <= 1080.0f);
    // A word longer than a line is cut and the frame still holds everything.
    w.title = "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const Built cut = build(w, 720, 1280);
    CHECK(cut.m.title_lines >= 3);
    for (const nue_bootui_quad& q : cut.quads) CHECK(inside(q, 0.0f, 0.0f, 720.0f, 1280.0f));
    // No title at all is still a window.
    w.title = nullptr; w.line_a = nullptr;
    const Built empty = build(w, 1280, 720);
    CHECK_EQ(empty.result, NUE_OK);
    CHECK_NEAR(empty.m.box_h, 180.0, 0.01);
}

TEST_CASE(an_error_shows_its_code_in_the_strip) {
    const uint32_t hot = nue::bootui::palette().hot;
    nue_bootui_window error;
    nue_bootui_error_window(NUE_BOOTUI_ERROR_DISK_FULL, nullptr, &error);
    error.game = "NEED FOR SPEED UNDERGROUND 2";
    const Built e = build(error, 1280, 720);
    const Built m = build(window(NUE_BOOTUI_MESSAGE, "DISK SATURATED"), 1280, 720);
    CHECK(count_colour(e, hot, e.m.box_x, e.m.box_y, e.m.box_w, 38.0f) > 20);     // "ERR D15K" in the strip
    CHECK_EQ(count_colour(m, hot, m.m.box_x, m.m.box_y, m.m.box_w, 38.0f), 0);
    CHECK(e.m.line_a_lines == 1 && e.m.line_b_lines == 1);
    // Its two lines are written out: nothing of them at the start, all of them later.
    const uint32_t soft = nue::bootui::palette().soft;
    const Built early = build(error, 1280, 720, 0.2);
    CHECK_EQ(count_colour(early, soft, e.m.box_x, e.m.box_y, e.m.box_w, e.m.box_h), 0);
    CHECK(count_colour(e, soft, e.m.box_x, e.m.box_y, e.m.box_w, e.m.box_h) > 10);
}

TEST_CASE(the_general_errors_have_codes_of_four_letters_and_digits) {
    for (int i = 0; i < NUE_BOOTUI_ERROR_COUNT; ++i) {
        nue_bootui_window w;
        CHECK_EQ(nue_bootui_error_window(nue_bootui_error(i), nullptr, &w), NUE_OK);
        CHECK_EQ(w.kind, uint32_t(NUE_BOOTUI_ERROR));
        CHECK_EQ(w.struct_size, uint32_t(sizeof w));
        CHECK(w.title && w.title[0] && w.line_a && w.line_a[0] && w.line_b && w.line_b[0]);
        CHECK_EQ(std::strlen(w.code), size_t(4));
        bool letter = false, digit = false, plain = true;
        for (const char* p = w.code; *p; ++p) {
            if (*p >= 'A' && *p <= 'Z') letter = true;
            else if (*p >= '0' && *p <= '9') digit = true;
            else plain = false;
        }
        CHECK(letter && digit && plain);
        for (int j = 0; j < i; ++j) {
            nue_bootui_window other;
            nue_bootui_error_window(nue_bootui_error(j), nullptr, &other);
            CHECK(std::strcmp(other.code, w.code) != 0);
        }
        nue_bootui_window said;
        nue_bootui_error_window(nue_bootui_error(i), "WHAT HAPPENED HERE", &said);
        CHECK_STR(said.line_a, "WHAT HAPPENED HERE");
    }
    nue_bootui_window w;
    CHECK_EQ(nue_bootui_error_window(NUE_BOOTUI_ERROR_COUNT, nullptr, &w), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_bootui_error_window(NUE_BOOTUI_ERROR_UNKNOWN, nullptr, nullptr), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(the_same_calls_give_the_same_frame) {
    nue_bootui_window w = window(NUE_BOOTUI_LOADING, "RECOMPILING SHADERS");
    w.progress = 0.61f;
    w.line_b = "SHADER 130 OF 212";
    for (double age : {0.1, 0.25, 3.7}) {
        const Built a = build(w, 1920, 1080, age), b = build(w, 1920, 1080, age);
        CHECK_EQ(a.quads.size(), b.quads.size());
        CHECK(a.quads.size() == b.quads.size() && std::memcmp(a.quads.data(), b.quads.data(), a.quads.size() * sizeof(nue_bootui_quad)) == 0);
    }
    // A new title is not the settled one yet: letters are still noise and rows are torn.
    const Built fresh = build(w, 1920, 1080, 0.1), settled = build(w, 1920, 1080, 3.7);
    CHECK(fresh.quads.size() != settled.quads.size() || std::memcmp(fresh.quads.data(), settled.quads.data(), fresh.quads.size() * sizeof(nue_bootui_quad)) != 0);
}

TEST_CASE(a_change_of_title_starts_it_settling_again) {
    nue_bootui_desc d{};
    d.struct_size = sizeof d;
    nue_bootui ui = nullptr;
    CHECK_EQ(nue_bootui_create(&d, &ui), NUE_OK);
    nue_bootui_window w = window(NUE_BOOTUI_LOADING, "VERIFYING FILES");
    std::vector<nue_bootui_quad> settled(20000), again(20000), changed(20000);
    uint32_t n_settled = 0, n_again = 0, n_changed = 0;
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 10.0, settled.data(), 20000, &n_settled), NUE_OK);     // new at 10.0
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 20.0, settled.data(), 20000, &n_settled), NUE_OK);     // settled
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 20.0, again.data(), 20000, &n_again), NUE_OK);
    CHECK(n_settled == n_again && std::memcmp(settled.data(), again.data(), n_settled * sizeof(nue_bootui_quad)) == 0);
    w.title = "RECOMPILING SHADERS";
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 20.0, changed.data(), 20000, &n_changed), NUE_OK);     // new again, at 20.0
    nue_bootui_window same = window(NUE_BOOTUI_LOADING, "RECOMPILING SHADERS");
    const Built reference = build(same, 1280, 720, 100.0);
    CHECK(n_changed != reference.quads.size() || std::memcmp(changed.data(), reference.quads.data(), n_changed * sizeof(nue_bootui_quad)) != 0);
    nue_bootui_destroy(ui);
}

TEST_CASE(bad_arguments_are_refused) {
    nue_bootui ui = nullptr;
    CHECK_EQ(nue_bootui_create(nullptr, nullptr), NUE_ERR_INVALID_ARGUMENT);
    nue_bootui_desc bad{};
    CHECK_EQ(nue_bootui_create(&bad, &ui), NUE_ERR_INVALID_ARGUMENT);                   // struct_size 0
    CHECK_EQ(nue_bootui_create(nullptr, &ui), NUE_OK);                                  // no description: nothing at the right of the top bar
    nue_bootui_metrics m{};
    CHECK_EQ(nue_bootui_get_metrics(ui, &m), NUE_ERR_BAD_STATE);                        // no frame yet
    nue_bootui_window w = window(NUE_BOOTUI_MESSAGE, "HELLO");
    uint32_t count = 0;
    CHECK_EQ(nue_bootui_build(nullptr, &w, 1280, 720, 0.0, nullptr, 0, &count), NUE_ERR_INVALID_HANDLE);
    CHECK_EQ(nue_bootui_build(ui, nullptr, 1280, 720, 0.0, nullptr, 0, &count), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_bootui_build(ui, &w, 0, 720, 0.0, nullptr, 0, &count), NUE_ERR_INVALID_ARGUMENT);
    nue_bootui_window zero{};
    CHECK_EQ(nue_bootui_build(ui, &zero, 1280, 720, 0.0, nullptr, 0, &count), NUE_ERR_INVALID_ARGUMENT);
    w.kind = 9;
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 0.0, nullptr, 0, &count), NUE_ERR_INVALID_ARGUMENT);
    w.kind = NUE_BOOTUI_MESSAGE;
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 0.0, nullptr, 0, &count), NUE_ERR_BUFFER_TOO_SMALL);
    CHECK(count > 100);
    nue_bootui_quad one;
    CHECK_EQ(nue_bootui_build(ui, &w, 1280, 720, 0.0, &one, 1, &count), NUE_ERR_BUFFER_TOO_SMALL);
    CHECK_EQ(nue_bootui_get_metrics(ui, &m), NUE_OK);
    CHECK_EQ(nue_bootui_get_metrics(ui, nullptr), NUE_ERR_INVALID_ARGUMENT);
    // Drawing needs a graphics context; without one, or in a build without the graphics module, it says so.
    const nue_result drawn = nue_bootui_draw(ui, nullptr, &w);
    CHECK(drawn == NUE_ERR_UNSUPPORTED || drawn == NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_bootui_draw(nullptr, nullptr, &w), NUE_ERR_INVALID_HANDLE);
    nue_bootui_destroy(ui);
    nue_bootui_destroy(nullptr);
}

TEST_CASE(letters_outside_the_matrix_are_boxes) {
    using namespace nue::bootui;
    const std::vector<uint8_t> a = letters("a\xc3\xb1" "b");                  // a, n with tilde (two bytes), b
    CHECK_EQ(a.size(), size_t(3));
    CHECK(a.size() == 3 && a[0] == uint8_t('A' - 0x20) && a[1] == kLetterMissing && a[2] == uint8_t('B' - 0x20));
    const std::vector<uint8_t> d = letters("X \xc2\xb7 Y");                    // the middle dot of the top bar
    CHECK(d.size() == 5 && d[2] == kLetterMiddleDot);
    const std::vector<uint8_t> j = letters("\xe6\x97\xa5\xe6\x9c\xac");       // two letters of three bytes
    CHECK(j.size() == 2 && j[0] == kLetterMissing && j[1] == kLetterMissing);
    CHECK(letters("{~}").size() == 3 && letters("{~}")[0] == kLetterMissing);
    // Every letter of the matrix has seven rows of five columns, and the capital A is the A of the figures.
    const uint8_t* rows = glyph_rows(uint8_t('A' - 0x20));
    const uint8_t expected[7] = {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
    CHECK(std::memcmp(rows, expected, 7) == 0);
    for (int i = 0; i < 66; ++i) for (int r = 0; r < 7; ++r) CHECK((glyph_rows(uint8_t(i))[r] & 0xe0) == 0);
    CHECK(logo().count > 50 && logo().cols > logo().rows);
    CHECK_EQ(palette().amber, 0xffa51fffu);
    CHECK_EQ(mix(0x000000ffu, 0xffffffffu, 0.5f), 0x808080ffu);
}

TEST_MAIN_BEGIN
    RUN(the_three_kinds_are_the_same_box);
    RUN(the_scale_follows_the_frame_and_nothing_leaves_it);
    RUN(the_bar_lights_cell_by_cell);
    RUN(long_texts_wrap_and_the_box_grows);
    RUN(an_error_shows_its_code_in_the_strip);
    RUN(the_general_errors_have_codes_of_four_letters_and_digits);
    RUN(the_same_calls_give_the_same_frame);
    RUN(a_change_of_title_starts_it_settling_again);
    RUN(bad_arguments_are_refused);
    RUN(letters_outside_the_matrix_are_boxes);
TEST_MAIN_END
