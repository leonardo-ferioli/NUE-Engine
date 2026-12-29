// A whole program against the chip: the start of nxdk's pbkit and its first frames, every register and every word of it (pbkit_*.hpp), in RAM as large as a console's. With
// a NullGpu behind the real renderer and with a renderer that writes down; the FIFO inside the store and on its thread; the words in blocks and one by one.
#include "nue_legacy/d3d11x/null_gpu.hpp"
#include "nue_test.h"
#include "pbkit_words.hpp"

#include <memory>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

namespace {

constexpr uint32_t kRam = 64u << 20;
constexpr uint32_t kBuffer = PbkitProgram::kBufferBytes;

bool all_known(const TestMachine& machine) {
    for (const std::string& line : machine.logged) if (line.find("not known") != std::string::npos) return false;
    return true;
}

// Until the chip may be given its first word.
void registers(TestMachine& machine, Nv2a& chip, PbkitProgram& p) {
    chip.set_display(PbkitProgram::kWidth, PbkitProgram::kHeight, PbkitProgram::kPitch, 0x1E);         // the kernel, before the program starts

    p.switch_on();
    CHECK_EQ(p.r(0x000), 0x02A000A2u);
    CHECK_EQ(p.r(0x200), ~0u);
    CHECK_EQ(p.r(0x1804) & 7, 7u);
    const uint64_t before = p.ticks();
    machine.advance(1000000000);
    CHECK_NEAR(double(p.ticks() - before), 31250000.0, 31250.0);
    CHECK(!machine.line(kIrqGfx));                                  // sixty blanks went by, and the program had switched their interrupt off

    p.instance_memory();
    CHECK_EQ(p.r(0x2210), 0x03000100u);
    CHECK_EQ(p.r(0x2214), 0x00890110u);
    CHECK_EQ(p.r(0x710000), 0u);
    CHECK_EQ(p.r(0x714FFC), 0u);

    p.display();
    CHECK_EQ(unsigned(p.crtc(31)), 153u);                           // it was closed when the program came
    CHECK_EQ(unsigned(p.crtc(82)), 4u);
    CHECK_EQ(unsigned(p.crtc(27)), 5u);
    CHECK_EQ(p.r(0x600804) & 7, 2u);
    CHECK_EQ(p.r(0x808C), 0x04000400u);

    p.graphics_engine();
    chip.finish();
    CHECK_EQ(p.r(0x400700), 0u);
    CHECK_EQ(p.r(0x400780), 0x110Au);
    CHECK_EQ(p.r(0x4009A4), p.r(0x100200));
    p.w(0x400750, 0xEA0004);
    CHECK_EQ(p.r(0x400754), p.r(0x100204));                         // the same behind the window
    CHECK_EQ(p.r(0x400144), 0x10000100u);
    CHECK_EQ(p.r(0x400100), 0u);

    p.fifo_off();
    CHECK_EQ(p.r(0x3204), 1u);
    CHECK_EQ(p.r(0x711014), 0x000F0078u);                           // of channel 0, put away in its record
    CHECK_EQ(p.r(0x3224), 0u);                                      // of channel 1, from an empty one

    p.memory_objects();
    CHECK_EQ(p.instance(p.object(9), 0x0), 0xB03Du);
    CHECK_EQ(p.instance(p.object(9), 0x4), PbkitProgram::kLimit);
    CHECK_EQ(p.instance(p.object(12), 0x0), 0x2B03Du);
    CHECK_EQ(p.instance(p.object(8), 0x8), PbkitProgram::kNotes8 | 3);

    p.channel();
    chip.finish();
    CHECK_EQ(p.r(0x3204), 0x100u);
    CHECK_EQ(p.r(0x322C), p.object(6));
    CHECK_EQ(p.r(0x3224), 0x00086078u);
    CHECK_EQ(p.r(0x3220), 1u);
    CHECK_EQ(p.r(0x7110A0), p.context());                          // the table of contexts, at 0x110A blocks

    p.graphics_objects();
    CHECK_EQ(p.r(0x710000 + 8 * 13 + 4), 0x80010000 | p.object(13));
    CHECK_EQ(p.instance(p.object(14), 0), 0x01000039u);

    CHECK_EQ(machine.raised(kIrqGfx), 0u);
    p.start_pushbuffer();
    CHECK_EQ(p.r(0x800044), PbkitProgram::kPushbuffer);             // the word at address 0 has sent it there
    CHECK_EQ(machine.raised(kIrqGfx), 0u);
}

void words(TestMachine& machine, Nv2a& chip, PbkitProgram& p) {
    bind_objects(p);
    p.wait_idle();
    CHECK_EQ(p.switches, 1u);                                       // asked once, for the first of four objects
    CHECK_EQ(p.r(0x400144), 0x10010100u);
    CHECK_EQ(p.r(0x400148) & 0x1F000001, 1u);                       // channel 0, and the context says that it has a 3D object
    CHECK_EQ(p.r(0x400160) & 0xFF, 0x97u);                          // the objects of the subchannels, as an interrupt routine finds them
    CHECK_EQ(p.r(0x400168) & 0xFF, 0x39u);
    CHECK_EQ(p.r(0x40016C) & 0xFF, 0x9Fu);
    CHECK_EQ(p.r(0x400170) & 0xFF, 0x62u);

    set_defaults(p);
    set_screen(p);
    set_states(p);
    draw_into(p, p.buffers[p.back], true);
    p.w(0x600800, p.buffers[0]);
    p.wait_idle();
    CHECK_EQ(p.outer, 2u + 3 * 4);
    CHECK_EQ(p.noise, 1u);
    p.w(0x400750, 0xE00050);
    CHECK_EQ(p.r(0x400754), 1u);
    CHECK_EQ(p.r(0x400094), 4u);
    CHECK_EQ(p.r(0x100300 + 4), 0x84000000u);
    CHECK_EQ(p.r(0x400910), PbkitProgram::kDepth | 3);
    CHECK_EQ(p.r(0x400914), PbkitProgram::kDepth + kBuffer - 1);
    CHECK_EQ(p.instance(p.object(9), 0x8), p.buffers[1] | 3);
    CHECK_EQ(p.instance(p.object(9), 0x4), kBuffer - 1);
    CHECK_EQ(p.instance(p.object(10), 0x8), PbkitProgram::kDepth | 3);
    CHECK_EQ(p.r(0x400710) & 0x77700000, 0x30100000u);              // of three pictures, number 0 is read and number 1 is written

    for (uint32_t n = 1; n <= 4; ++n) {
        clear_depth(p);
        finish_frame(p);
        p.wait_idle();
        CHECK_EQ(p.finished, n);
        CHECK_EQ(p.r(0x600800), p.buffers[(n - 1) % 3]);            // not before the blank
        CHECK_EQ(p.r(0x400710) & 0x77700000, 0x30000000u | (n - 1) % 3 << 24 | (n + 1) % 3 << 20);
        machine.advance(16700000);
        p.interrupts();
        CHECK_EQ(p.blanks, n);
        CHECK_EQ(p.r(0x600800), p.buffers[n % 3]);
        CHECK_EQ(p.r(0x400710) & 0x77700000, 0x30000000u | n % 3 << 24 | (n + 1) % 3 << 20);
    }
    p.rewind();
    p.wait_idle();
    CHECK_EQ(p.r(0x800044), PbkitProgram::kPushbuffer);
    CHECK_EQ(p.switches, 1u);
    CHECK_EQ(p.errors, 0u);
    CHECK(!p.stuck);
    CHECK(!machine.line(kIrqGfx));
    CHECK(all_known(machine));
}

void with_null_gpu(bool threaded, bool word_by_word) {
    TestMachine machine(kRam);
    nue::d3d11x::NullGpu gpu;
    Nv2a chip(machine, gpu, {.threaded = threaded, .refresh = 60});
    PbkitProgram p(machine, chip, word_by_word);
    registers(machine, chip, p);
    words(machine, chip, p);
}

// The same program, and the state that its last clear has.
KelvinState recorded(bool threaded, bool word_by_word) {
    TestMachine machine(kRam);
    RecordingRenderer renderer;
    Nv2a chip(machine, renderer, {.threaded = threaded, .refresh = 60});
    PbkitProgram p(machine, chip, word_by_word);
    registers(machine, chip, p);
    words(machine, chip, p);
    CHECK(machine.logged.empty());
    CHECK_EQ(renderer.count(Asked::Clear), 4u);
    CHECK_EQ(renderer.count(Asked::Draw), 0u);
    const Call* shown = renderer.last(Asked::Present);
    CHECK(shown && shown->picture.address == p.buffers[1] && shown->picture.width == 640 && shown->picture.pitch == 2560 && shown->picture.format == 0x1E);
    // each clear went into the picture that the memory object named when its words were read
    uint32_t n = 0;
    for (const Call& c : renderer.calls) {
        if (c.what != Asked::Clear) continue;
        CHECK_EQ(c.value, 3u);
        CHECK_EQ(c.state->color.base, p.buffers[(1 + n++) % 3]);
        CHECK_EQ(c.state->color.limit, kBuffer - 1);
        CHECK_EQ(c.state->zeta.base, PbkitProgram::kDepth);
        CHECK_EQ(c.state->zeta.limit, kBuffer - 1);
    }
    const Call* last = renderer.last(Asked::Clear);
    return last ? *last->state : KelvinState();
}

bool same(const KelvinState& a, const KelvinState& b) {
    return a.registers == b.registers && a.program == b.program && std::memcmp(&a.constants, &b.constants, sizeof a.constants) == 0;
}

}  // namespace

TEST_CASE(null_gpu) { with_null_gpu(false, false); }
TEST_CASE(null_gpu_threaded) { with_null_gpu(true, false); }
TEST_CASE(null_gpu_word_by_word) { with_null_gpu(true, true); }

TEST_CASE(state) {
    const auto s = std::make_unique<KelvinState>(recorded(false, false));
    CHECK_EQ(s->get(kSurfaceFormat), 0x128u);
    CHECK_EQ(s->get(kSurfacePitch), 2560u << 16 | 2560);
    CHECK_EQ(s->get(kClipX), 640u << 16);
    CHECK_EQ(s->get(kZetaClearValue), 0xFFFFFF00u);
    CHECK_EQ(s->get(kDepthFunction), 0x203u);
    CHECK_EQ(s->get(kPolygonModeBack), 0x1B02u);
    CHECK_EQ(s->get(kStageInputs), 0x00210000u);
    CHECK_EQ(s->get(kWindowClipY + 4 * 7), 479u << 16);
    CHECK_EQ(s->getf(kDepthMaximum), 16777215.0f);
    CHECK_EQ(s->getf(kViewportScale + 4), -240.0f);
    CHECK_EQ(s->constants[0x3A][0], 320.0f);                        // the viewport is in the constants too
    CHECK_EQ(s->constants[0x3B][1], 240.53125f);
    CHECK_EQ(s->constants[0x3C][3], 2.0f);
    CHECK_EQ(s->constants[0x3E][2], -1.0f);
    CHECK_EQ(s->constants[0x40][0], 1.0f);                          // and so are the planes of the texture coordinates
    CHECK_EQ(s->constants[0x5B][3], 1.0f);
    // The program memory is what the context had. Slots by twos, as the program fills it.
    const std::array<uint32_t, 4> instruction = {0, 0x000C001B, 0x0436086C, 0x10700FF9}, nothing{};
    CHECK(s->program[0] == instruction && s->program[1] == nothing && s->program[134] == instruction && s->program[135] == nothing);

    CHECK(same(*s, *std::make_unique<KelvinState>(recorded(true, false))));
    CHECK(same(*s, *std::make_unique<KelvinState>(recorded(false, true))));
    CHECK(same(*s, *std::make_unique<KelvinState>(recorded(true, true))));
}

TEST_MAIN_BEGIN
    RUN(null_gpu);
    RUN(null_gpu_threaded);
    RUN(null_gpu_word_by_word);
    RUN(state);
TEST_MAIN_END
