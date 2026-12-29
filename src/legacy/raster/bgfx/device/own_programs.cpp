#include "own_programs.hpp"

namespace nue::legacy::raster::gpu {

namespace {

using B = ProgramBuilder;

// Where pixel i of `to` pixels lies on `from` texels: (i + 1/2) * from / to, exactly, as one whole number divided by another. A division on a graphics card may end up on the wrong side of a whole number,
// so its result is only a first guess.
struct Where { B::Value left, share; };                        // the texel, not yet cut to the rectangle, and how far it is to the next one
Where where(B& b, bool between) {                              // `between`: counted from the centre of a texel, not from its edge
    const auto one = b.value(1), two = b.value(2), to = B::swizzle(b.constant(0), 2, 3, 2, 3), from = B::swizzle(b.constant(1), 2, 3, 2, 3);
    const auto i = b.sub(b.floor(B::swizzle(b.position(), 0, 1, 0, 1)), B::swizzle(b.constant(0), 0, 1, 0, 1));
    auto above = b.mul(b.mad(i, two, one), from);
    if (between) above = b.sub(above, to);
    const auto below = b.mul(to, two);
    auto guess = b.floor(b.div(above, below));
    guess = b.sub(guess, b.less(above, b.mul(guess, below)));
    guess = b.add(guess, b.less_equal(b.mul(b.add(guess, one), below), above));
    return {guess, b.div(b.sub(above, b.mul(guess, below)), below)};
}
// The texel of a place on the rectangle, whose edge is repeated outside.
B::Value texel(B& b, B::Value x, B::Value y) {
    const auto start = B::swizzle(b.constant(1), 0, 1, 0, 1), last = b.sub(B::swizzle(b.constant(1), 2, 3, 2, 3), b.value(1));
    const auto at = b.select(b.value(1, 0, 1, 0), x, y), cut = b.max(b.min(at, last), b.value(0));
    return b.fetch(0, b.mul(b.add(cut, start), b.value(1, 1, 0, 0)));
}
B::Value copied(B& b) {
    const auto place = where(b, false).left;
    return texel(b, place, place);
}

constexpr float kTop = 16777215;                               // 24 bits

}  // namespace

PixelProgram own_program(Own which) {
    B b;
    switch (which) {
        case Own::constant:
            b.output(b.constant(0));
            return b.finish("constant");
        case Own::copy_point:
            b.output(copied(b));
            return b.finish("copy");
        case Own::copy_linear: {
            const Where w = where(b, true);
            const auto next = b.add(w.left, b.value(1)), x = B::red(w.share), y = B::green(w.share);
            const auto upper = b.lerp(texel(b, w.left, w.left), texel(b, next, w.left), x), lower = b.lerp(texel(b, w.left, next), texel(b, next, next), x);
            b.output(b.lerp(upper, lower, y));
            return b.finish("copy, smooth");
        }
        case Own::present: {
            // Half a texel stays away from the edges: beyond them begins what is not to be shown. constant 0 is 1 / the size of the texture here.
            const auto start = B::swizzle(b.constant(1), 0, 1, 0, 1), size = B::swizzle(b.constant(1), 2, 3, 2, 3), half = b.value(0.5f);
            const auto at = b.min(b.max(b.mad(b.texcoord(), size, start), b.add(start, half)), b.sub(b.add(start, size), half));
            b.output(b.join(b.sample(0, b.mul(at, b.constant(0))), b.value(1)));
            return b.finish("present");
        }
        case Own::depth_to_words: {
            const auto here = b.mul(b.floor(b.position()), b.value(1, 1, 0, 0));
            const auto depth = b.round(b.mul(B::red(b.fetch(0, here)), b.value(kTop)));
            const auto higher = b.floor(b.mul(depth, b.value(1.0f / 256, 1.0f / 65536, 1, 1))), low = b.sub(depth, b.mul(B::red(higher), b.value(256)));      // the word without 8 and without 16 bits, and the 8 lowest
            const auto middle = b.sub(B::red(higher), b.mul(B::green(higher), b.value(256)));
            const auto bytes = b.select(b.value(1, 0, 0, 0), low, b.select(b.value(0, 1, 0, 0), middle, B::green(higher)));
            b.output(b.mul(b.div(bytes, b.value(255)), b.value(1, 1, 1, 0)));
            return b.finish("depth to words");
        }
        case Own::words_to_depth: {
            const auto bytes = b.round(b.mul(copied(b), b.value(255))), word = b.dot3(bytes, b.value(1, 256, 65536, 0));
            // A division may be off by a few of its last bits, and one of them is already another word: what is missing is added.
            const auto depth = b.div(word, b.value(kTop));
            b.output(b.value(0));
            b.output_depth(b.add(depth, b.div(b.sub(word, b.mul(depth, b.value(kTop))), b.value(kTop))));
            return b.finish("words to depth");
        }
        case Own::words_to_stencil: {
            const auto stencil = b.round(b.mul(B::alpha(copied(b)), b.value(255)));
            b.discard(b.equal(b.band(stencil, b.constant(2)), b.value(0)));
            b.output(b.value(0));
            return b.finish("words to stencil");
        }
        case Own::count: break;
    }
    return b.finish("nothing");
}

}  // namespace nue::legacy::raster::gpu
