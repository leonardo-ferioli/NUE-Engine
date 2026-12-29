#include "fragment/stage_programs.hpp"

#include "fragment/layout.hpp"
#include "fragment/sampling.hpp"
#include "fragment/texel.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {

struct Result {
    Val color;                                                      // with signs, for the combiners
    Texel texel;                                                    // the bytes, for the stages after it
    Val dot;
};

class Runner {
public:
    Runner(Writer& writer, const Flags& flags) : w(writer), c(writer.c), f(flags) {}

    Stages run() {
        Stages made;
        for (uint32_t n = 0; n < 4; ++n) {
            r[n].dot = c.number(0);
            if (f.stage[n].program == Program::DotDepth) made.depth = depth_of(n);
            else stage(n);
            made.color[n] = r[n].color;
        }
        return made;
    }

private:
    Writer& w;
    Code& c;
    const Flags& f;
    std::array<Result, 4> r;

    Val place(uint32_t n) { return w.texture_coordinate(n); }
    Val direction(uint32_t n) { return pick(place(n), {0, 1, 2}); }
    Val plane(Val s, Val t) { return join({s, t, c.number(0)}); }
    const Texel& source(uint32_t n) { return r[f.stage[n].source].texel; }

    void set(uint32_t n, Val color) { r[n].color = color; r[n].texel = {color, 0}; }

    // The dot product of the coordinates of a stage with the vector that it makes of its source.
    Val dot_of(uint32_t n) { return dot(direction(n), dot_vector(source(n), f.stage[n].dot_mapping)); }

    // The unit that reads textures ends here: signs, luminance, and a fragment that dies of its alpha.
    void read(uint32_t n, const Lookup& lookup, Val luminance = {}) {
        const Stage& s = f.stage[n];
        Lookup l = lookup;
        if (!l.reference.id) l.reference = c.number(0);
        r[n].texel = read_texture(w, s, n, l);
        Val color = with_signs(r[n].texel, s.signs);
        if (luminance.id) {
            color = limit(join({color[0] * luminance, color[1] * luminance, color[2] * luminance, color[3]}), -1, 1);
            r[n].texel = {limit(color, 0, 1), 0};
        }
        // Less than half a step of 1/255 away from 0. The most negative bytes live.
        if (s.alpha_kill) w.kill_if(absolute(color[3]) < 0.5f / 255.0f);
        r[n].color = color;
    }

    // Kills by the sign of each coordinate.
    void clip(uint32_t n) {
        const Val positive_or_not = select(place(n) < 0.0f, c.number(1, 4), c.number(0, 4));    // 1 for what is negative
        w.kill_if(any_of(absolute(positive_or_not - w.stage_row(n, kStageClip)) > 0.5f));
        set(n, c.number(0, 4));
    }

    // The source's blue and green are signed bytes, in 1/128, whatever the state says; its red is not signed and scales the light.
    void bump(uint32_t n, bool luminance) {
        const Val signed_source = signed_bytes(source(n)) * (1.0f / 128.0f), blue = signed_source[2], green = signed_source[1];
        const Val matrix = w.stage_row(n, kStageBump), at = place(n), numbers = w.stage_row(n, kStageNumbers);
        const Val s = at[0] + matrix[0] * blue + matrix[3] * green, t = at[1] + matrix[1] * blue + matrix[2] * green;
        const Val light = luminance ? unsigned_bytes(source(n))[0] * (1.0f / 255.0f) * numbers[0] + numbers[1] : Val{};
        read(n, {join({s, t, at[2]}), false, {}}, light);
    }

    // Not checked against a console. The two stages before hold directions as two 16-bit angles, theta in the high half of the word and phi in the low one: the first
    // is the eye's, the second the light's. The volume has the reflected light over both thetas and the difference of the phis.
    void brdf(uint32_t n) {
        const Texel &eye = r[n - 2].texel, &light = r[n - 1].texel;
        const Val turn = low_word(eye) - low_word(light);
        read(n, {join({high_word(eye), high_word(light), turn}) * (1.0f / 65535.0f), false, {}});
    }

    // About the normal, which need not have length 1. A normal of 0 reflects nowhere.
    Val reflected(Val normal, Val eye) {
        const Val square = dot(normal, normal);
        const Val back = normal * (dot(normal, eye) * 2.0f / square) - eye;
        return select(square > 0.0f, back, c.number(0, 3));
    }

    // One dot product divided by the other, for each fragment. The chip gives this stage no colour.
    Val depth_of(uint32_t n) {
        r[n].dot = dot_of(n);
        set(n, c.number(0, 4));
        return r[n - 1].dot / r[n].dot;
    }

    void stage(uint32_t n) {
        const Program program = f.stage[n].program;
        if (makes_dot(program)) r[n].dot = dot_of(n);
        const Val own = r[n].dot;
        const auto normal = [&](Val third) { return join({r[1].dot, r[2].dot, third}); };
        switch (program) {
            case Program::Flat: { const Val at = place(n); read(n, {plane(at[0] / at[3], at[1] / at[3]), false, {}}); break; }
            case Program::Volume: { const Val at = place(n), over = direction(n) / at[3]; read(n, {over, false, over[2]}); break; }
            case Program::Cube: read(n, {direction(n), true, {}}); break;
            case Program::PassThrough: set(n, limit(place(n), 0, 1)); break;
            case Program::ClipPlane: clip(n); break;
            case Program::Bump: bump(n, false); break;
            case Program::BumpLuminance: bump(n, true); break;
            case Program::Brdf: brdf(n); break;
            case Program::DotFlat: read(n, {plane(r[n - 1].dot, own), false, {}}); break;
            // The third row of the normal is of the next stage, before that one runs.
            case Program::DotReflectDiffuse: read(n, {normal(third_row_after(n)), true, {}}); break;
            case Program::DotReflectSpecular: read(n, {reflected(normal(own), join({place(1)[3], place(2)[3], place(3)[3]})), true, {}}); break;
            case Program::DotReflectConstant: read(n, {reflected(normal(own), pick(c.row(kRowEye), {0, 1, 2})), true, {}}); break;
            case Program::DotVolume: read(n, {normal(own), false, own}); break;
            case Program::DotCube: read(n, {normal(own), true, {}}); break;
            case Program::DependentAlphaRed: { const Val b = unsigned_bytes(source(n)) * (1.0f / 255.0f); read(n, {plane(b[3], b[0]), false, {}}); break; }
            case Program::DependentGreenBlue: { const Val b = unsigned_bytes(source(n)) * (1.0f / 255.0f); read(n, {plane(b[1], b[2]), false, {}}); break; }
            case Program::DotProduct: set(n, c.number(0, 4)); break;
            default: set(n, c.numbers(0, 0, 0, 1)); break;          // no program, or a stage that is off
        }
    }

    // A stage cannot read itself: a third row that names the stage of the reflection takes stage 0.
    Val third_row_after(uint32_t n) {
        const Stage& next = f.stage[n + 1];
        return dot(direction(n + 1), dot_vector(r[next.source < n ? next.source : 0].texel, next.dot_mapping));
    }
};

}  // namespace

Stages run_stages(Writer& w, const Flags& flags) { return Runner(w, flags).run(); }

}  // namespace nue::legacy::xbox::gfx::frag
