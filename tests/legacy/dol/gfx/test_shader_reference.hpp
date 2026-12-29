// The pixel pipeline of the console on the CPU, one pixel at a time, read off the registers as the documents describe them. It is written apart from the generator: it knows
// nothing of keys or shaders, so that a field which the key leaves out by mistake shows as a different colour.
#pragma once
#include "test_shader_kit.hpp"

#include <algorithm>

namespace reference {
using namespace kit;

struct Pixel {
    bool gone = false;
    int rgb[3] = {};                                                // 0 to 255, before the frame buffer cuts bits off
    int alpha = 0;                                                  // the one that blends
    int z = 0;                                                      // 24 bits
    bool fogged = false;
};

inline int field(const State& s, uint32_t reg, uint32_t at, uint32_t count) { return int(s.bp[reg] >> at & ((1u << count) - 1)); }
inline int with_sign(uint32_t v, uint32_t count) { return v & 1u << (count - 1) ? int(v) - (1 << count) : int(v); }

// (d +- lerp(a, b, c) + bias) * scale: the lerp has the weights 256 - c and c, c stretched to 0..256, and is scaled before it is rounded
inline int combine(int a, int b, int c, int d, int bias, bool subtract, int scale, bool clamp) {
    const int weight = c >= 128 ? c + 1 : c;
    const int left = scale == 1 ? 2 : scale == 2 ? 4 : 1;
    const int lerp = (a * (256 - weight) + b * weight) * left;
    const int rounded = (lerp + (scale == 3 ? 0 : subtract ? 127 : 128)) / 256;                      // never negative: a and b are bytes
    int v = (d + (bias == 1 ? 128 : bias == 2 ? -128 : 0)) * left + (subtract ? -rounded : rounded);
    if (scale == 3) v = v >= 0 ? v / 2 : -((1 - v) / 2);            // half, towards minus infinity
    return clamp ? std::clamp(v, 0, 255) : std::clamp(v, -1024, 1023);
}

struct Coordinates { std::array<std::array<int, 2>, 8> at{}; int count = 0; std::array<int, 2> of(int i) const { return i < count ? at[size_t(i)] : at[0]; } };

inline Coordinates fixed_coordinates(const State& s, const PixelInput& in) {
    Coordinates out;
    out.count = std::min(field(s, 0x00, 0, 4), 8);
    for (int i = 0; i < out.count; ++i) {
        const float q = in.coordinate[i][2];
        for (int axis = 0; axis < 2; ++axis) {
            const float size = float(field(s, uint32_t(0x30 + 2 * i + axis), 0, 16) + 1), v = q == 0 ? in.coordinate[i][axis] : in.coordinate[i][axis] / q;
            out.at[size_t(i)][size_t(axis)] = int(v * size * 128.0f);
        }
    }
    return out;
}

inline Pixel console_pixel(const State& s, const PixelInput& in, const TextureFunction& texture) {
    const Coordinates coordinates = fixed_coordinates(s, in);

    // r, g, b, a of the previous result and of the registers 0 to 2, and of the four constants
    int registers[4][4], constants[4][4];
    for (int i = 0; i < 4; ++i) {
        const uint32_t low = s.tev_registers[size_t(2 * i)], high = s.tev_registers[size_t(2 * i + 1)], k_low = s.tev_constants[size_t(2 * i)], k_high = s.tev_constants[size_t(2 * i + 1)];
        registers[i][0] = with_sign(low & 2047, 11), registers[i][3] = with_sign(low >> 12 & 2047, 11), registers[i][2] = with_sign(high & 2047, 11), registers[i][1] = with_sign(high >> 12 & 2047, 11);
        constants[i][0] = int(k_low & 255), constants[i][3] = int(k_low >> 12 & 255), constants[i][2] = int(k_high & 255), constants[i][1] = int(k_high >> 12 & 255);
    }

    // The indirect textures are read first
    const int lookups = std::min(field(s, 0x00, 16, 3), 4);
    std::array<Bytes, 4> looked{};
    for (int i = 0; i < lookups; ++i) {
        const auto at = coordinates.of(field(s, 0x27, uint32_t(6 * i + 3), 3));
        const uint32_t scale = s.bp[size_t(0x25 + i / 2)] >> 8 * (i % 2);
        looked[size_t(i)] = texture(uint32_t(field(s, 0x27, uint32_t(6 * i), 3)), at[0] >> (scale & 15), at[1] >> (scale >> 4 & 15));
    }

    const int stages = field(s, 0x00, 10, 4) + 1;
    int s_at = 0, t_at = 0;                                         // the coordinate, which a stage may take over from the one before
    Bytes raw{};                                                    // the last texel that was read
    int color_target = 0, alpha_target = 0;
    for (int n = 0; n < stages; ++n) {
        const uint32_t order = s.bp[size_t(0x28 + n / 2)] >> 12 * (n % 2), indirect = s.bp[size_t(0x10 + n)];
        const uint32_t color = s.bp[size_t(0xC0 + 2 * n)], alpha = s.bp[size_t(0xC1 + 2 * n)], konst = s.bp[size_t(0xF6 + n / 2)] >> (n % 2 ? 14 : 4);

        // ---- the coordinate
        const auto regular = coordinates.of(int(order >> 3 & 7));
        const bool there = int(indirect & 3) < lookups;
        const Bytes texel = looked[indirect & 3];
        const int stu[3] = {texel[3], texel[2], texel[1]}, format = int(indirect >> 2 & 3);
        const int bump_select = int(indirect >> 7 & 3), matrix = int(indirect >> 9 & 3), kind = int(indirect >> 11 & 3);
        int offset[2] = {0, 0}, bump = 0;
        if (there && bump_select) bump = (stu[bump_select - 1] << (format == 0 ? 0 : 6 - format)) & 0xF8;
        if (there && matrix && kind != 3) {
            int used[3];
            for (int i = 0; i < 3; ++i) used[i] = (stu[i] >> (format == 0 ? 0 : format + 2)) + (indirect >> (4 + i) & 1 ? (format == 0 ? -128 : 1) : 0);
            const uint32_t* const m = &s.bp[size_t(0x06 + 3 * (matrix - 1))];
            const int exponent = int((m[0] >> 22 & 3) + (m[1] >> 22 & 3) * 4 + (m[2] >> 22 & 1) * 16) - 17;
            for (int row = 0; row < 2; ++row) {
                int64_t v = 0;                                      // the product fits 32 bits, unlike what a shift to the left makes of it
                if (kind == 0) {
                    for (int i = 0; i < 3; ++i) v += int64_t(with_sign(m[i] >> 11 * row & 2047, 11)) * used[i];
                    v >>= 3;
                } else v = int64_t(int32_t(uint32_t(regular[size_t(row)]) * uint32_t(used[kind - 1]))) >> 8;
                offset[row] = int32_t(uint32_t(exponent < 0 ? v >> -exponent : v * (int64_t(1) << exponent)));
            }
        }
        const auto wrap = [](int v, uint32_t mode) { return mode == 0 ? v : mode > 5 ? 0 : v & ((256 >> (mode - 1)) * 128 - 1); };
        const bool add = indirect >> 20 & 1;
        const auto cut = [](uint32_t v) { return with_sign(v & 0xFFFFFF, 24); };
        s_at = cut(uint32_t(add ? s_at : 0) + uint32_t(wrap(regular[0], indirect >> 13 & 7)) + uint32_t(offset[0]));
        t_at = cut(uint32_t(add ? t_at : 0) + uint32_t(wrap(regular[1], indirect >> 16 & 7)) + uint32_t(offset[1]));

        // ---- what the stage reads
        const auto swapped = [&](const Bytes& from, uint32_t table) {
            const uint32_t first = s.bp[size_t(0xF6 + 2 * table)], second = s.bp[size_t(0xF7 + 2 * table)];
            return Bytes{from[first & 3], from[first >> 2 & 3], from[second & 3], from[second >> 2 & 3]};
        };
        Bytes texture_color{};
        if (coordinates.count && order >> 6 & 1) raw = texture_color = texture(order & 7, s_at, t_at);
        else if (coordinates.count) texture_color = {255, 255, 255, 255};
        texture_color = swapped(texture_color, alpha >> 2 & 3);
        Bytes raster{};
        const uint32_t channel = order >> 7 & 7;
        for (size_t i = 0; i < 4; ++i)
            raster[i] = channel < 2 ? int(std::nearbyint(std::clamp(in.color[channel][i], 0.0f, 1.0f) * 255.0f)) : channel == 5 ? bump : channel == 6 ? bump + bump / 32 : 0;
        raster = swapped(raster, alpha & 3);
        const auto constant = [&](uint32_t select, uint32_t component, bool for_alpha) {
            constexpr int kEighths[8] = {255, 223, 191, 159, 128, 96, 64, 32};
            if (select < 8) return kEighths[select];
            if (select < 12 || (select < 16 && for_alpha)) return 0;
            return select < 16 ? constants[select - 12][component] : constants[select & 3][(select >> 2) - 4];
        };
        const auto color_input = [&](uint32_t what, uint32_t i) -> int {
            const int registers_and_more[16] = {registers[0][i], registers[0][3], registers[1][i], registers[1][3], registers[2][i], registers[2][3], registers[3][i], registers[3][3],
                                                texture_color[i], texture_color[3], raster[i], raster[3], 255, 128, constant(konst & 31, i, false), 0};
            return registers_and_more[what & 15];
        };
        const auto alpha_input = [&](uint32_t what) -> int {
            const int all[8] = {registers[0][3], registers[1][3], registers[2][3], registers[3][3], texture_color[3], raster[3], constant(konst >> 5 & 31, 3, true), 0};
            return all[what & 7];
        };

        // ---- and what it makes of it
        int result[4];
        const auto half = [&](uint32_t env, int a, int b, int c, int d) {
            const int bias = int(env >> 16 & 3), scale = int(env >> 20 & 3);
            const bool op = env >> 18 & 1, clamp = env >> 19 & 1;
            if (bias != 3) return combine(a, b, c, d, bias, op, scale, clamp);
            if (scale < 3) {                                        // both halves compare what the colour half has as a and b
                a = b = 0;
                for (int k = scale; k >= 0; --k) {
                    a = a * 256 + (color_input(color >> 12, uint32_t(k)) & 255);
                    b = b * 256 + (color_input(color >> 8, uint32_t(k)) & 255);
                }
            }
            const int v = d + ((op ? a == b : a > b) ? c : 0);
            return clamp ? std::clamp(v, 0, 255) : std::clamp(v, -1024, 1023);
        };
        for (uint32_t i = 0; i < 3; ++i)
            result[i] = half(color, color_input(color >> 12, i) & 255, color_input(color >> 8, i) & 255, color_input(color >> 4, i) & 255, color_input(color, i));
        result[3] = half(alpha, alpha_input(alpha >> 13) & 255, alpha_input(alpha >> 10) & 255, alpha_input(alpha >> 7) & 255, alpha_input(alpha >> 4));
        color_target = int(color >> 22 & 3), alpha_target = int(alpha >> 22 & 3);
        for (int i = 0; i < 3; ++i) registers[color_target][i] = result[i];
        registers[alpha_target][3] = result[3];
    }

    // ---- the end
    Pixel out;
    for (int i = 0; i < 3; ++i) out.rgb[i] = registers[color_target][i] & 255;
    out.alpha = registers[alpha_target][3] & 255;
    const auto holds = [&](int function, int r) {
        const bool less = out.alpha < r, same = out.alpha == r, more = out.alpha > r;
        return ((function & 1) && less) || ((function & 2) && same) || ((function & 4) && more);     // the codes are a bit for each outcome
    };
    const bool first = holds(field(s, 0xF3, 16, 3), field(s, 0xF3, 0, 8)), second = holds(field(s, 0xF3, 19, 3), field(s, 0xF3, 8, 8));
    const int logic = field(s, 0xF3, 22, 2);
    out.gone = !(logic == 0 ? first && second : logic == 1 ? first || second : logic == 2 ? first != second : first == second);
    if (out.alpha == 1) out.alpha = 0;

    out.z = int(std::clamp(in.place[2] * 16777216.0f, 0.0f, 16777215.0f));
    if (const int operation = field(s, 0xF5, 2, 2)) {
        const int type = field(s, 0xF5, 0, 2);
        const int from = type == 0 ? raw[3] : type == 1 ? raw[3] * 256 + raw[0] : raw[0] * 65536 + raw[1] * 256 + raw[2];
        out.z = (from + field(s, 0xF4, 0, 24) + (operation == 1 ? out.z : 0)) & 0xFFFFFF;
    }

    const int x = int(in.place[0]), y = int(in.place[1]);
    if (field(s, 0x43, 0, 3) == 1 && field(s, 0x41, 2, 1)) {
        constexpr int kSteps[2][2] = {{0, 2}, {3, 1}};              // by y and x
        for (int& c : out.rgb) c += kSteps[y & 1][x & 1] - c / 64;
    }

    if (const int type = field(s, 0xF1, 21, 3)) {
        out.fogged = true;
        const auto parameter = [&](uint32_t reg) { return number(uint32_t(field(s, reg, 19, 1)) << 31 | uint32_t(field(s, reg, 11, 8)) << 23 | uint32_t(field(s, reg, 0, 11)) << 12); };
        double a = parameter(0xEE), c = parameter(0xF1), distance;
        if (field(s, 0xF1, 20, 1)) distance = a * out.z / 16777216.0;
        else {
            const int below = field(s, 0xEF, 0, 24) - (out.z >> field(s, 0xF0, 0, 5));
            distance = a * 16777216.0 / (below ? below : 1);
        }
        if (field(s, 0xE8, 10, 1)) {                                // the ten factors: from the edge (0) to the middle (9)
            const double off = (in.place[0] - (field(s, 0xE8, 0, 10) - 342)) / number(s.xf[0x1A]);
            const double at = std::clamp(9.0 - std::fabs(off) * 9.0, 0.0, 9.0);
            const auto factor = [&](int i) { const uint32_t two = s.bp[size_t(0xE9 + std::min(i, 9) / 2)]; return double(std::min(i, 9) % 2 ? two & 4095 : two >> 12 & 4095) / 64.0; };
            const double k = std::max(factor(int(at)) + (factor(int(at) + 1) - factor(int(at))) * (at - int(at)), 1.0 / 65536);
            distance *= std::sqrt(off * off + k * k) / k;
        }
        double f = std::clamp(distance - c, 0.0, 1.0);
        if (type == 4) f = 1 - std::exp2(-8 * f);
        if (type == 5) f = 1 - std::exp2(-8 * f * f);
        if (type == 6) f = std::exp2(-8 * (1 - f));
        if (type == 7) f = std::exp2(-8 * (1 - f) * (1 - f));
        const int amount = int(std::nearbyint(f * 256));
        for (int i = 0; i < 3; ++i) out.rgb[i] = (out.rgb[i] * (256 - amount) + field(s, 0xF2, uint32_t(16 - 8 * i), 8) * amount) >> 8;
    }
    return out;
}

// What the frame buffer gets of it: 6 bits of each number, or 8. A float of the shader's output as such a number; -1 when it is none.
inline int kept(int v, bool six) { return six ? v >> 2 : v; }
inline int as_kept(float v, bool six) {
    const float scaled = v * (six ? 63.0f : 255.0f), whole = std::nearbyint(scaled);
    return std::fabs(scaled - whole) < 1e-3f && whole >= 0 ? int(whole) : -1;
}

// Does the shader's answer show this pixel? `slack`: how far fog, which is worked out in real numbers, may be off.
inline bool shows(const State& s, const Pixel& want, const PixelResult& got, int slack = 0) {
    if (!got.ok) return false;
    if (want.gone || got.gone) return want.gone == got.gone;
    const bool six = field(s, 0x43, 0, 3) == 1, constant = six && field(s, 0x42, 8, 1) && field(s, 0x41, 4, 1);
    bool same = true;
    for (int i = 0; i < 3; ++i) same &= std::abs(as_kept(got.color[size_t(i)], six) - kept(want.rgb[i], six)) <= slack;
    same &= as_kept(got.color[3], six) == kept(constant ? field(s, 0x42, 0, 8) : want.alpha, six);
    if (got.has_second) same &= as_kept(got.second[3], false) == want.alpha;
    return same;
}
inline void tell(const char* what, const State& s, const Pixel& want, const PixelResult& got) {
    std::printf("  %s: the console has %d %d %d %d%s, the shader %g %g %g %g%s\n", what, want.rgb[0], want.rgb[1], want.rgb[2], want.alpha, want.gone ? " (thrown away)" : "",
                double(got.color[0] * 255), double(got.color[1] * 255), double(got.color[2] * 255), double(got.color[3] * 255), got.gone ? " (thrown away)" : "");
    std::printf("  0x00 %06X, 0x43 %06X, 0xF3 %06X, 0x27 %06X\n", s.bp[0], s.bp[0x43], s.bp[0xF3], s.bp[0x27]);
    for (int n = 0; n <= field(s, 0, 10, 4); ++n)
        std::printf("  stage %d: colour %06X, alpha %06X, order %03X, indirect %06X, konst %06X\n", n, s.bp[size_t(0xC0 + 2 * n)], s.bp[size_t(0xC1 + 2 * n)],
                    s.bp[size_t(0x28 + n / 2)] >> 12 * (n % 2) & 0xFFF, s.bp[size_t(0x10 + n)], s.bp[size_t(0xF6 + n / 2)]);
}

// Runs the same pixels through the shader of a state and through the reference. Returns how many differ; the first few are printed.
inline int differences(const char* what, const State& s, Random& r, int pixels, const std::function<PixelInput(Random&)>& input, int slack = 0) {
    static int told = 0;
    Program program(make_pixel_shader(pixel_key(s)));
    PixelUniforms uniforms;
    fill(s, uniforms);
    int wrong = 0;
    for (int i = 0; i < pixels; ++i) {
        const PixelInput in = input(r);
        const Pixel want = console_pixel(s, in, scattered);
        const PixelResult got = run_pixel(program, uniforms, in, scattered);
        if (shows(s, want, got, slack)) continue;
        ++wrong;
        if (told++ < 5) tell(what, s, want, got);
    }
    return wrong;
}

// ---- random registers of the pixel pipeline
inline void random_sizes(Random& r, State& s) {
    for (uint32_t i = 0; i < 8; ++i) {
        put(s.bp[i < 4 ? 0x88 + i : 0xA8 + i - 4], 0, 10, (1u << r.below(11)) - 1);                 // powers of two: the kit can tell the exact coordinate then
        put(s.bp[i < 4 ? 0x88 + i : 0xA8 + i - 4], 10, 10, (1u << r.below(11)) - 1);
        for (uint32_t axis = 0; axis < 2; ++axis) put(s.bp[0x30 + 2 * i + axis], 0, 16, r.chance(70) ? (1u << r.below(11)) - 1 : r.below(1024));
    }
}
inline void random_stages(Random& r, State& s, uint32_t stages, uint32_t coordinates) {
    put(s.bp[0], 0, 4, coordinates);
    put(s.bp[0], 10, 4, stages - 1);
    for (uint32_t n = 0; n < 16; ++n) {                             // the stages beyond the last one too: nothing may read them
        uint32_t &color = s.bp[0xC0 + 2 * n], &alpha = s.bp[0xC1 + 2 * n];
        color = r.next() & 0xFFFFFF, alpha = r.next() & 0xFFFFFF;
        for (uint32_t i = 0; i < 4; ++i) {                          // as in games: constants for some of the arguments
            if (r.chance(25)) put(color, 4 * i, 4, r.chance(70) ? 15 : 12);
            if (r.chance(25)) put(alpha, 4 + 3 * i, 3, 7);
        }
        if (r.chance(60)) put(color, 16, 2, 0);
        if (r.chance(60)) put(alpha, 16, 2, 0);
        put(s.bp[0x28 + n / 2], n & 1 ? 12 : 0, 10, r.next());
        if (r.chance(60)) put(s.bp[0x28 + n / 2], n & 1 ? 19 : 7, 3, r.below(2));
    }
    for (uint32_t n = 0; n < 8; ++n) s.bp[0xF6 + n] = r.next() & 0xFFFFFF;
    for (uint32_t n = 0; n < 8; ++n) s.tev_registers[n] = r.next() & 0x7FFFFF, s.tev_constants[n] = r.next() & 0x7FFFFF;
}
inline void random_indirect(Random& r, State& s) {
    put(s.bp[0], 16, 3, r.below(5));
    for (uint32_t i = 0x06; i < 0x0F; ++i) s.bp[i] = r.next() & 0xFFFFFF;
    for (uint32_t m = 0; m < 3; ++m) put(s.bp[0x06 + 3 * m], 22, 2, r.next()), put(s.bp[0x07 + 3 * m], 22, 2, r.chance(70) ? 3 : r.next()), put(s.bp[0x08 + 3 * m], 22, 1, r.chance(20));
    for (uint32_t n = 0; n < 16; ++n) {
        s.bp[0x10 + n] = r.next() & 0x1FFFFF;
        if (r.chance(30)) s.bp[0x10 + n] = 0;
        if (r.chance(40)) put(s.bp[0x10 + n], 13, 6, 0);
    }
    s.bp[0x25] = r.next() & 0xFFFF;
    s.bp[0x26] = r.next() & 0xFFFF;
    s.bp[0x27] = r.next() & 0xFFFFFF;
    for (uint32_t n = 0; n < 16; ++n) {                             // and stages that show it
        if (r.chance(60)) put(s.bp[0x28 + n / 2], n & 1 ? 18 : 6, 1, 1);
        if (r.chance(30)) put(s.bp[0x28 + n / 2], n & 1 ? 19 : 7, 3, 5 + r.below(2));                 // the bump alpha
        if (r.chance(50)) put(s.bp[0xC0 + 2 * n], 0, 4, 8 + r.below(4));
    }
}
inline PixelInput random_input(Random& r) {
    PixelInput in;
    for (auto& c : in.color) for (float& f : c) f = r.chance(20) ? float(r.below(2)) : float(r.below(256)) / 255.0f;
    for (auto& t : in.coordinate) t[0] = r.real(-2, 2), t[1] = r.real(-2, 2), t[2] = r.chance(60) ? 1.0f : r.chance(10) ? 0.0f : r.real(0.25f, 4);
    in.place[0] = float(r.below(640)) + 0.5f;
    in.place[1] = float(r.below(528)) + 0.5f;
    in.place[2] = r.real(0, 1);
    return in;
}

}  // namespace reference
