// Exports are kept until the program ends: a part of a component may come in a second export, and what is done with them depends on all of them.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

std::array<Cell, 4>& Translator::exported(Exported& of, uint32_t n, uint32_t last) {
    if (n > last) stop("an export to a place that does not exist (%u)", n);
    const auto [it, fresh] = of.try_emplace(n);
    if (fresh) for (Cell& cell : it->second) cell = c_.cell(c_.t_u, c_.u(0));
    return it->second;
}

void Translator::export_registers(const Export& e) {
    for (uint32_t n = 0; n < e.burst; ++n) {
        const uint32_t to = e.base + n;
        std::array<Cell, 4>* cells = nullptr;
        if (e.type == 0) {
            if (!is_pixel()) stop("a pixel export in a program that has no pixels");
            if (to == 61) { cells = &depth_export_; exports_depth_ = true; }
            else cells = &exported(colors_, to, 7);
        } else if (is_pixel()) {
            stop("a pixel program exports a vertex");
        } else if (e.type == 1) {
            if (to < 60) stop("a position export to %u", to);
            cells = &exported(positions_, to - 60, 3);
        } else if (e.type == 2) {
            cells = &exported(parameters_, to, 31);
        } else {
            stop("an export of type %u", e.type);
        }
        Four v{};
        for (uint32_t k = 0; k < 4; ++k) if (e.select[k] < 4) v[k] = read_maybe((e.source + n) & 127, e.source_relative, e.select[k]);
        for (uint32_t k = 0; k < 4; ++k) if (e.select[k] < 6) c_.store((*cells)[k], e.select[k] < 4 ? v[k] : c_.u(e.select[k] == 5 ? 0x3F800000 : 0));
    }
}

Id Translator::vector_of(std::array<Cell, 4>& from) {
    Module::Words parts;
    for (Cell& cell : from) parts.push_back(c_.as_f(c_.load(cell)));
    return c_.m.construct(c_.vec(c_.t_f, 4), parts);
}

// A pixel that is thrown away goes on until the end: its neighbours need it for their differences.
void Translator::kill(Id condition) {
    kills_ = true;
    c_.store(killed_, c_.or_b(c_.load(killed_), condition));
}

}  // namespace nue::legacy::wiiu::latte::translation
