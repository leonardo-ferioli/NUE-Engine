// The rows of the constant buffer of a fragment shader. The numbers that a program of the console may change from draw to draw are here, so that a change makes no new shader.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx::frag {

enum Row : uint32_t {
    kRowCombiner = 0,                                               // constants 0 and 1 of combiner stage n: 2 * n and 2 * n + 1. One pair for all stages is written eight times
    kRowFinal = 16,                                                 // the final combiner's two
    kRowFogColor = 18,
    kRowFogCurve,                                                   // x + y * distance - 1.5
    kRowFinish,                                                     // x: the alpha reference, 0 to 255; y: the depth that the depth buffer's 1.0 stands for
    kRowEye,                                                        // the constant eye vector of reflections
    kRowStage,                                                      // texture stage n: from kRowStage + n * kRowsOfStage
};
enum StageRow : uint32_t {
    kStageScale,                                                    // of the coordinates: 1 over the size where they are texels
    kStageOffset,                                                   // added after it: 4 texels of border
    kStageSize,                                                     // xy: of level 0 in memory; zw: 1 over it
    kStageKey,                                                      // the colour key's bytes, 0 to 255
    kStageKeyWeight,                                                // 0 where the format has no such channel
    kStageBump,                                                     // the matrix, by the order of its registers: 00, 01, 11, 10
    kStageNumbers,                                                  // xy: luminance scale and offset; z: the depth that a texture's 1.0 stands for
    kStageClip,                                                     // of each coordinate: 0 draws where it is not negative, 1 where it is
    kRowsOfStage,
};
constexpr uint32_t kRows = kRowStage + 4 * kRowsOfStage;

}  // namespace nue::legacy::xbox::gfx::frag
