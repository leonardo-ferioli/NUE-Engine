// run(), as long as it lasts: which image is bound, what was compared when, and the unknown code that the program has come through.
//
// Comparing a program with its image costs a few microseconds, so it must not happen more often than something may have changed. An `epoch` is the time between two such events; what
// was compared in this epoch is still right.
#pragma once
#include "runtime/extent.hpp"
#include "runtime/missed.hpp"
#include "runtime/registry.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::cell_spu {

class Runner {
public:
    explicit Runner(SPUContext& ctx) : ctx_(ctx) {}
    SPULeave run();

private:
    struct Unknown {                                                    // code without an image, or a place of an image without a function
        UnknownCode code;
        uint64_t identity;
        MissedCode* missed;
        uint32_t epoch;                                                 // when it was last seen to be the same
        uint32_t asked;                                                 // the epoch in which the registry was asked about it
        uint64_t since = 0;                                             // instructions of it that were interpreted since then
    };

    bool stay();                                                        // false: ctx.leave says that the program does not go on
    void look_round();
    bool translated(uint32_t pc);                                       // an image covers pc, and it is bound now
    void bind(Place place);
    void unbind();
    Unknown* unknown_at(uint32_t pc);
    bool still_there(Unknown& unknown);
    void interpret_at(uint32_t pc);

    SPUContext& ctx_;
    Place bound_;
    uint32_t epoch_ = 1, bound_epoch_ = 0;
    uint32_t changed_ = 0, images_ = 0;                                 // ctx.image_changed and the number of registered images in this epoch
    std::vector<Place> recent_;                                         // the images that were bound, the last one first
    std::vector<Unknown> unknown_;
};

}  // namespace nue::legacy::cell_spu
