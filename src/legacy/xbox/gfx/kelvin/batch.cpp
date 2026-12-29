// What lies between kBeginEnd with a primitive and kBeginEnd with 0: ranges of the arrays, indices, vertices in the stream in the arrays' layout, or vertices by hand.
#include "kelvin/front_end.hpp"

namespace nue::legacy::xbox::gfx {

void FrontEnd::begin_end(uint32_t value) {
    if (value == 0) {
        if (!open_) return;                                         // Direct3D ends once more than it begins when it resets the chip
        hand_over();
        open_ = false;
        return;
    }
    if (value > uint32_t(Primitive::Polygon)) return links_.say_once("a batch of a primitive beyond 10 was begun");
    if (open_) {
        links_.say_once("a batch was begun inside another one");
        hand_over();
    }
    open_ = true;
    batch_.primitive = Primitive(value);
}

// The renderer gets one draw per batch with one kind of vertices in it. The lists keep their storage from draw to draw.
void FrontEnd::hand_over() {
    if (fill_ != Fill::None) {
        refresh_memory();
        mark_drawn();
        links_.draws().draw(state_, batch_);
    }
    fill_ = Fill::None;
    batch_.ranges.clear();
    batch_.indices.clear();
    batch_.inline_words.clear();
    batch_.vertices.clear();
}

// False: the word came outside a batch and belongs to nothing.
bool FrontEnd::fill_with(Fill what) {
    if (!open_) { links_.say_once("vertices came outside a batch"); return false; }
    if (fill_ == what || fill_ == Fill::None) { fill_ = what; return true; }
    if (fill_ == Fill::Arrays && what == Fill::Elements) {
        // Ranges and indices are the same thing to the chip, vertices of the arrays by number: the ranges become indices, in their place.
        for (const Batch::Range& r : batch_.ranges) for (uint32_t n = 0; n < r.count; ++n) batch_.indices.push_back(r.first + n);
        batch_.ranges.clear();
        fill_ = what;
        return true;
    }
    if (fill_ == Fill::Elements && what == Fill::Arrays) return true;       // draw_arrays writes them as indices
    links_.say_once("a batch has vertices of two kinds: they are drawn one after the other");
    hand_over();
    fill_ = what;
    return true;
}

void FrontEnd::draw_arrays(uint32_t value) {
    const uint32_t first = value & 0x00FFFFFF, count = (value >> 24) + 1;
    if (!fill_with(Fill::Arrays)) return;
    if (fill_ == Fill::Elements) {
        for (uint32_t n = 0; n < count; ++n) batch_.indices.push_back(first + n);
        return;
    }
    // One word carries 256 vertices at most, so a longer draw comes in pieces. They are one draw: a strip goes on from one to the next.
    if (!batch_.ranges.empty() && batch_.ranges.back().first + batch_.ranges.back().count == first) batch_.ranges.back().count += count;
    else batch_.ranges.push_back({first, count});
}

void FrontEnd::element(uint32_t index) { if (fill_with(Fill::Elements)) batch_.indices.push_back(index); }
void FrontEnd::inline_word(uint32_t value) { if (fill_with(Fill::Inline)) batch_.inline_words.push_back(value); }

// A position that comes outside a batch only changes the attribute's present value.
void FrontEnd::vertex_done() { if (open_ && fill_with(Fill::Vertices)) batch_.vertices.push_back(state_.attribute); }

}  // namespace nue::legacy::xbox::gfx
