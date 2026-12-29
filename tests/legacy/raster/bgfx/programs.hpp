// The programs that the tests of this module translate or draw: those of the scenes, and one for each operation. Their operands come from the
// place of the pixel: that is an exact number on every host, which the coordinates of a triangle are not, and no compiler can calculate with it beforehand.
#pragma once

#include "raster/software_scenes.hpp"

#include <string>
#include <vector>

namespace raster_test {

struct OperationProgram {
    PixelProgram program;
    int steps;                                                 // of 8 bits, at most, between two hosts
};

// One program for each operation, on kSceneSize pixels each way. x goes from 0 to 1 across the picture, and y down it, a little shifted so that no pixel lies on a line where a comparison changes its mind. Every
// result is made to fit in 0..1.
inline std::vector<OperationProgram> operation_programs() {
    using B = ProgramBuilder;
    std::vector<OperationProgram> all;
    auto add = [&](const char* name, auto&& body) {
        B b;
        const auto place = b.mad(b.position(), b.value(1.0f / 64, 31.0f / 2048, 0, 0), b.value(0, 3.0f / 256, 0, 0));
        b.output(body(b, B::red(place), B::green(place)));
        all.push_back({b.finish(name), 1});
    };
    // Four different things in the four lanes: x, y, 1 - x, x + y - 1/2.
    auto lanes = [](B& b, B::Value x, B::Value y) {
        const auto sum = b.sub(b.add(x, y), b.value(0.5f));
        return b.select(b.value(1, 0, 0, 0), x, b.select(b.value(0, 1, 0, 0), y, b.select(b.value(0, 0, 1, 0), b.sub(b.value(1), x), sum)));
    };
    auto whole = [](B& b, B::Value v, float scale) { return b.floor(b.mul(b.clamp01(v), b.value(scale))); };

    add("mov", [&](B& b, auto x, auto y) { return b.mov(lanes(b, x, y)); });
    add("add", [&](B& b, auto x, auto y) { return b.mul(b.add(lanes(b, x, y), y), b.value(0.5f)); });
    add("sub", [&](B& b, auto x, auto y) { return b.sub(lanes(b, x, y), b.mul(y, b.value(0.5f))); });
    add("mul", [&](B& b, auto x, auto y) { return b.mul(lanes(b, x, y), y); });
    add("mad", [&](B& b, auto x, auto y) { return b.mad(lanes(b, x, y), y, b.mul(x, b.value(0.25f))); });
    add("div", [&](B& b, auto x, auto y) { return b.div(lanes(b, x, y), b.add(y, b.value(1))); });
    add("min", [&](B& b, auto x, auto y) { return b.min(lanes(b, x, y), y); });
    add("max", [&](B& b, auto x, auto y) { return b.max(lanes(b, x, y), y); });
    add("floor", [&](B& b, auto x, auto y) { return b.mul(b.add(b.floor(b.mul(b.sub(lanes(b, x, y), b.value(0.5f)), b.value(7.3f))), b.value(5)), b.value(0.1f)); });
    add("fract", [&](B& b, auto x, auto y) { return b.fract(b.mul(b.sub(lanes(b, x, y), b.value(0.47f)), b.value(2.7f))); });
    add("round", [&](B& b, auto x, auto y) { return b.mul(b.round(b.mul(lanes(b, x, y), b.value(7.3f))), b.value(0.1f)); });
    // Exactly half way between two whole numbers goes to the even one.
    add("round, half way", [&](B& b, auto x, auto y) { return b.mul(b.round(b.add(whole(b, lanes(b, x, y), 8), b.value(0.5f))), b.value(0.1f)); });
    add("sqrt", [&](B& b, auto x, auto y) { return b.sqrt(b.max(lanes(b, x, y), b.value(0))); });
    add("exp2", [&](B& b, auto x, auto y) { return b.mul(b.exp2(b.mul(b.sub(lanes(b, x, y), b.value(0.5f)), b.value(3))), b.value(0.25f)); });
    add("log2", [&](B& b, auto x, auto y) { return b.mul(b.log2(b.add(b.mul(b.abs(lanes(b, x, y)), b.value(6)), b.value(1.1f))), b.value(0.3f)); });
    add("dot3", [&](B& b, auto x, auto y) { return b.mul(b.dot3(lanes(b, x, y), b.value(0.5f, 0.25f, 0.2f, 100)), b.value(1, 0.5f, 0.25f, 1)); });
    add("dot4", [&](B& b, auto x, auto y) { return b.mul(b.dot4(lanes(b, x, y), b.value(0.4f, 0.2f, 0.2f, 0.1f)), b.value(1, 0.5f, 0.25f, 1)); });
    add("less", [&](B& b, auto x, auto y) { return b.less(lanes(b, x, y), y); });
    add("less_equal", [&](B& b, auto x, auto y) { return b.less_equal(whole(b, lanes(b, x, y), 6), whole(b, y, 6)); });
    add("equal", [&](B& b, auto x, auto y) { return b.equal(whole(b, lanes(b, x, y), 6), whole(b, y, 6)); });
    add("not_equal", [&](B& b, auto x, auto y) { return b.not_equal(whole(b, lanes(b, x, y), 6), whole(b, y, 6)); });
    add("select", [&](B& b, auto x, auto y) { return b.select(b.less(lanes(b, x, y), b.value(0.4f)), x, y); });
    add("negated and absolute", [&](B& b, auto x, auto y) { return b.add(B::neg(B::abs(b.sub(lanes(b, x, y), b.value(0.5f)))), b.value(0.75f)); });
    add("band", [&](B& b, auto x, auto y) { return b.div(b.band(whole(b, lanes(b, x, y), 255.9f), whole(b, y, 255.9f)), b.value(255)); });
    add("bor", [&](B& b, auto x, auto y) { return b.div(b.bor(whole(b, lanes(b, x, y), 255.9f), whole(b, y, 255.9f)), b.value(255)); });
    add("bxor", [&](B& b, auto x, auto y) { return b.div(b.bxor(whole(b, lanes(b, x, y), 255.9f), whole(b, y, 255.9f)), b.value(255)); });
    add("shl", [&](B& b, auto x, auto y) { return b.div(b.band(b.shl(whole(b, lanes(b, x, y), 255.9f), whole(b, y, 9.9f)), b.value(255)), b.value(255)); });
    add("shr", [&](B& b, auto x, auto y) { return b.div(b.shr(whole(b, lanes(b, x, y), 255.9f), whole(b, y, 9.9f)), b.value(255)); });
    // By 32 and more nothing is left, and what is below 0 counts as 0.
    add("shifts, far", [&](B& b, auto x, auto y) { return b.div(b.shr(b.value(16711680), b.mul(whole(b, lanes(b, x, y), 5.9f), b.value(8))), b.value(65280)); });
    add("bits of less than nothing", [&](B& b, auto x, auto y) { return b.div(b.bor(whole(b, x, 15.9f), b.mul(b.sub(lanes(b, x, y), b.value(2)), b.value(100))), b.value(255)); });
    // 0 / 0 is no number: `min` and `max` give the other one, no comparison but `not_equal` holds.
    add("no number", [&](B& b, auto x, auto y) {
        const auto zero = b.mul(whole(b, x, 0.5f), y), none = b.div(zero, zero);
        const auto least = b.min(none, x), most = b.max(y, none);
        const auto comparisons = b.add(b.mul(b.less(none, x), b.value(0.5f)), b.mul(b.not_equal(none, none), b.value(0.25f)));
        return b.select(b.value(1, 0, 0, 0), least, b.select(b.value(0, 1, 0, 0), most, b.select(b.value(0, 0, 1, 0), comparisons, b.equal(none, none))));
    });
    add("discard", [&](B& b, auto x, auto y) {
        b.discard(b.less(b.fract(b.mul(x, b.value(4))), b.value(0.3f)));
        b.discard(b.less(b.value(0.8f), y));
        return lanes(b, x, y);
    });
    add("position", [&](B& b, auto, auto) { return b.mul(b.position(), b.value(1.0f / 64, 1.0f / 64, 1, 0.5f)); });
    return all;
}

// Programs that read textures 0 to 3 (rgba8, a chain of levels in 0 and 1), the constants 1 and 3 and the second pair of coordinates, and one that writes a depth.
inline std::vector<OperationProgram> texture_programs() {
    using B = ProgramBuilder;
    std::vector<OperationProgram> all;
    {
        B b;
        b.output(b.sample(0, b.texcoord()));
        all.push_back({b.finish("sample"), 2});
    }
    {
        B b;
        const auto level = b.floor(b.mul(B::green(b.texcoord()), b.value(6)));
        b.output(b.sample_level(1, b.select(b.value(1, 1, 0, 0), b.texcoord(), level)));
        all.push_back({b.finish("sample_level"), 2});
    }
    {
        // From 3 texels outside on the left to 3 outside on the right, in level 1 and in one that is not there.
        B b;
        const auto at = b.sub(b.floor(b.mul(b.texcoord(), b.value(22))), b.value(3));
        const auto level = b.select(b.less(B::red(b.texcoord()), b.value(0.9f)), b.value(1), b.value(9));
        b.output(b.fetch(0, b.select(b.value(1, 1, 0, 0), at, level)));
        all.push_back({b.finish("fetch"), 1});
    }
    {
        // The same texture with its sampler and without one: OpenGL needs two names for it.
        B b;
        const auto sampled = b.sample(2, b.extra()), fetched = b.fetch(2, b.mul(b.floor(b.mul(b.texcoord(), b.value(8))), b.value(1, 1, 0, 0)));
        b.output(b.add(b.mul(sampled, b.constant(3)), b.mul(fetched, b.constant(1))));
        all.push_back({b.finish("sampled and fetched"), 2});
    }
    {
        B b;
        const auto here = b.mul(b.floor(b.position()), b.value(1, 1, 0, 0));
        b.output(b.add(b.mul(b.fetch(3, here), b.color0()), b.color1()));
        b.output_depth(b.mul(b.position(), b.value(1.0f / 128)));
        all.push_back({b.finish("writes a depth"), 2});
    }
    return all;
}

}  // namespace raster_test
