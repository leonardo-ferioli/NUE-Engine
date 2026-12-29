// The rows of the constant buffer of every vertex shader. One layout for all of them: vertex_constants (constants.cpp) fills the whole without knowing the shader, and a
// change of a number never makes a new shader. A shader declares only as many rows as it can read.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx::vtx {

enum Row : uint32_t {
    kRowConstants = 0,                                              // the 192 rows of the constant memory: a program's constants, the fixed function's matrices
    kRowAttributes = 192,                                           // 16: present values of the attributes that do not come with each vertex
    kRowTarget = 208,                                               // 2 / width, 2 / height, 1 / largest depth
    kRowFog = 209,                                                  // bias, multiplier, third parameter (nobody knows what it does)
    kRowPointSize = 210,                                            // in pixels
    kRowsOfProgram,

    // what only the fixed function reads
    kRowPointCurve = kRowsOfProgram,                                // A, B, C of A + B d + C d^2, and the factor of 1 / sqrt of that
    kRowPointLimits,                                                // bias, addend, least, greatest
    kRowSceneAmbient, kRowEmission,                                 // the material's alpha in w of the first
    kRowBackSceneAmbient, kRowBackEmission,
    kRowSpecular, kRowBackSpecular,                                 // L, M, N of (x + L) / (M x + N)
    kRowLights,                                                     // kLightRows for each of eight
};
enum LightRow : uint32_t {
    kLightRowAmbient, kLightRowDiffuse, kLightRowSpecular, kLightRowBackAmbient, kLightRowBackDiffuse, kLightRowBackSpecular,
    kLightRowHalf, kLightRowDirection,                              // of an infinite light
    kLightRowPosition, kLightRowAttenuation,                        // of a local one: the range in w of the position
    kLightRowSpotDirection, kLightRowSpotFalloff,
    kLightRows,
};
constexpr uint32_t kRowsOfFixed = kRowLights + 8 * kLightRows;

// Where the fixed function's matrices and vectors lie in the constant memory.
enum ConstantRow : uint32_t {
    kConstantComposite = 0x00, kConstantModelView = 0x08 /* 8 rows per matrix, its inverse in the last 4 */, kConstantEyePosition = 0x38, kConstantFogPlane = 0x39,
    kConstantViewportOffset = 0x3B, kConstantTexGen = 0x40 /* 8 rows per stage: planes of S, T, R, Q, then the texture matrix */,
};

}  // namespace nue::legacy::xbox::gfx::vtx
