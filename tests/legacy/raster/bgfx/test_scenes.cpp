// The scenes of the CPU device's tests and one picture for each operation of a pixel program, on the graphics cards of this machine: the same pixels, one step of 8 bits apart at most where a scene does not
// allow more. The expected pictures are the CPU device's.
#include "programs.hpp"
#include "renderers.hpp"

using namespace raster_test;

namespace {

int renderers = 0;

BgfxOptions reading_the_target() {
    BgfxOptions options;
    options.read_target = true;
    return options;
}

std::vector<uint8_t> board(uint32_t width, uint32_t height, uint32_t levels, uint32_t seed) {       // rgba8: every texel another colour, and every level
    Random random;
    random.state += seed;
    std::vector<uint8_t> all;
    for (uint32_t level = 0; level < levels; ++level) for (uint32_t n = 0; n < std::max(1u, width >> level) * std::max(1u, height >> level) * 4; ++n) all.push_back(uint8_t(random.next()));
    return all;
}

// Both pictures of a program: the colour, and the depth that it writes.
std::vector<uint8_t> drawn(Device& device, const PixelProgram& program, bool depth) {
    scenes::Stage stage(device);
    DrawDesc d;
    d.program = stage.program(program);
    d.depth.write = depth;
    const uint8_t smooth[] = {0, 40, 90, 255, 200, 20, 60, 128, 30, 220, 10, 0, 90, 90, 255, 70};
    d.textures[0] = stage.texture(16, 16, Format::rgba8, board(16, 16, 5, 1).data(), 5);
    d.textures[1] = stage.texture(16, 8, Format::rgba8, board(16, 8, 5, 2).data(), 5);
    d.textures[2] = stage.texture(2, 2, Format::rgba8, smooth);
    d.textures[3] = stage.texture(32, 32, Format::rgba8, board(32, 32, 1, 3).data());
    d.samplers[1].mips = true;
    d.samplers[2].min = d.samplers[2].mag = Filter::linear;
    d.samplers[2].u = Wrap::clamp;
    d.samplers[2].v = Wrap::mirror;
    const Float4 constants[] = {{}, {0.25f, 0.5f, 0.75f, 0.5f}, {}, {0.75f, 0.5f, 0.25f, 0.5f}};
    d.constants = constants;
    stage.begin({1, 0, 1, 0});
    auto corner = [](float x, float y) {                       // over the whole picture and as much again on the right and below
        Vertex v = scenes::texel(scenes::color(scenes::vertex(x * 64, y * 64, 0.25f), uint8_t(200 - 60 * x), uint8_t(40 + 90 * y), 90, 130), x, y);
        v.s1 = x * 2.9f - 0.8f, v.t1 = y * 2.7f - 0.3f;
        v.color1[0] = 40, v.color1[3] = 100;
        return v;
    };
    stage.draw(d, {corner(0, 0), corner(2, 0), corner(0, 2)});
    std::vector<uint8_t> all = stage.end();
    if (depth) {
        const std::vector<uint8_t> words = pixels_of(device, stage.depth, Format::depth, kSceneSize, kSceneSize);
        all.insert(all.end(), words.begin(), words.end());
    }
    return all;
}

}  // namespace

TEST_CASE(scenes_are_the_same) {
    renderers = on_every_renderer(reading_the_target(), [](Device& graphics, Device& software, const char* name) {
        CHECK(graphics.caps().read_target);
        for (const Scene& scene : all_scenes()) CHECK(alike((std::string(name) + ", " + scene.name).c_str(), Format::rgba8, kSceneSize, scene.draw(graphics), scene.draw(software), scene.steps));
        graphics.present({}, {});                              // nothing to show, and it goes on
        const Scene& first = all_scenes().front();
        CHECK(alike((std::string(name) + ", again").c_str(), Format::rgba8, kSceneSize, first.draw(graphics), first.draw(software), first.steps));
    });
}

// With so little room that the device has to send frames off in the middle of everything, and with bgfx on the same thread.
TEST_CASE(scenes_in_small_pieces) {
    BgfxOptions options = reading_the_target();
    options.view_limit = 4;
    options.program_limit = 16;
    options.scratch_limit = 1;
    options.single_threaded = true;
    on_every_renderer(options, [](Device& graphics, Device& software, const char* name) {
        for (int turn = 0; turn < 3; ++turn) {
            for (const Scene& scene : all_scenes()) CHECK(alike((std::string(name) + ", in pieces, " + scene.name).c_str(), Format::rgba8, kSceneSize, scene.draw(graphics), scene.draw(software), scene.steps));
        }
    });
}

TEST_CASE(operations_are_the_same) {
    on_every_renderer(reading_the_target(), [](Device& graphics, Device& software, const char* name) {
        for (const auto& all : {operation_programs(), texture_programs()}) {
            for (const OperationProgram& o : all) CHECK(alike((std::string(name) + ", " + o.program.name).c_str(), Format::rgba8, kSceneSize, drawn(graphics, o.program, false), drawn(software, o.program, false), o.steps));
        }
        const PixelProgram depth = texture_programs().back().program;
        const std::vector<uint8_t> mine = drawn(graphics, depth, true), expected = drawn(software, depth, true);
        const size_t half = expected.size() / 2;
        CHECK_EQ(mine.size(), expected.size());
        if (mine.size() == expected.size()) CHECK(alike((std::string(name) + ", the depth that a program writes").c_str(), Format::depth, kSceneSize, {mine.begin() + long(half), mine.end()}, {expected.begin() + long(half), expected.end()}, 1));
    });
}

TEST_MAIN_BEGIN
RUN(scenes_are_the_same);
if (renderers == 0) {
    std::printf("no renderer of bgfx starts here: skipped\n");
    status_ = 77;
} else {
    RUN(scenes_in_small_pieces);
    RUN(operations_are_the_same);
}
TEST_MAIN_END
