// What lies between the functions that something leads to: padding, data, and functions that nothing names. A function that is reached in a way nobody could follow stops
// the program with its address; one that is translated and never called costs a little space. So whatever is a function without doubt is taken for one.
#include "analyse/explore.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool::analysis {

bool fill_gaps(Explorer& e, bool all) {
    Code& code = e.code;
    bool found = false;
    for (size_t n = 0; n < code.parts().size(); ++n) {
        const uint32_t end = code.parts()[n].end;
        uint32_t gap = 0;                                                       // where this gap ends
        bool inside = false;                                                    // it lies in a function: the code behind it belongs to what is before it
        for (uint32_t at = code.parts()[n].begin; at < end;) {
            if (code.is(at, kReached | kTable)) { at += 4; continue; }
            if (code.is(at, kStart)) {
                Start& s = e.starts.at(at);
                if (s.outside && !s.size) s.size = std::max(at + 4, try_function(e, at).end) - at;
                at += s.outside ? s.size : 4;
                continue;
            }
            if (code.op(at) == Op::invalid || code.word(at) == kNop || code.is(at, kRefused)) { at += 4; continue; }
            if (at >= gap) {
                for (gap = at + 4; gap < end && !code.is(gap, kReached | kTable | kStart);) gap += 4;
                inside = gap < end && code.is(gap, kReached) && !code.is(gap, kStart);
            }
            // Unreached code in the middle of a function is what an optimiser left there, and a word that decodes behind data is more data. Only something that makes a frame of
            // its own is taken for a function in either place.
            const bool behind_data = at != code.parts()[n].begin && code.op(at - 4) == Op::invalid && code.word(at - 4) != 0;
            const bool placed = placed_like_a_start(code, at);
            if (prologue(code, at) ? all || placed : all && placed && !inside && !behind_data) {
                if (try_function(e, at).function) {
                    e.add(at);
                    e.run();
                    found = true;
                } else code.mark(at, kRefused);
            }
            if (!code.is(at, kReached)) at += 4;
        }
    }
    return found;
}

}  // namespace nue::legacy::ppc::tool::analysis
