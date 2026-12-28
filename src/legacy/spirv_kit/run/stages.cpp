// What comes from the stage before and goes to the one after.
#include "run/machine.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {

void Machine::take_inputs() {
    for (size_t i = 0; i < p_.variables.size(); ++i) {
        if (p_.variables[i].storage != Input) continue;
        for (const Leaf& l : p_.variables[i].leaves) {
            const auto& from = l.builtin != kNone ? io_.builtins : io_.inputs;
            const auto it = from.find(l.builtin != kNone ? l.builtin : l.location);
            if (it == from.end()) continue;                   // 0
            for (uint32_t c = 0; c < l.count && l.component + c < 4; ++c) {
                const uint32_t word = it->second[l.component + c];
                memory_[objects_[i].first + l.first + c] = l.kind == Kind::Bool ? word != 0 : word;
            }
        }
    }
}

void Machine::finish() {
    for (size_t i = 0; i < p_.variables.size(); ++i) {
        if (p_.variables[i].storage != Output) continue;
        const bool given = p_.variables[i].initializer != 0;
        for (const Leaf& l : p_.variables[i].leaves) {
            const uint32_t* words = memory_.data() + objects_[i].first + l.first;
            const uint8_t* stored = stored_.data() + objects_[i].first + l.first;
            const bool touched = given || std::any_of(stored, stored + l.count, [](uint8_t s) { return s != 0; });
            if (l.builtin == kNone) {
                Bits4& to = (l.index ? io_.second_outputs : io_.outputs)[l.location];
                for (uint32_t c = 0; c < l.count; ++c) {
                    to[l.component + c] = words[c];
                    if (!l.index && (given || stored[c])) io_.written[l.location] |= 1u << (l.component + c);
                }
                if (!l.index) io_.written.try_emplace(l.location, 0);
                continue;
            }
            switch (l.builtin) {
                case BiPosition: for (uint32_t c = 0; c < 4; ++c) io_.position[c] = as_float(words[c]); break;
                case BiPointSize: if (touched) io_.point_size = as_float(words[0]); break;
                case BiFragDepth: if (touched) io_.depth = as_float(words[0]); break;
                case BiClipDistance:
                    io_.clip_distance.resize(l.count);
                    for (uint32_t c = 0; c < l.count; ++c) io_.clip_distance[c] = as_float(words[c]);
                    break;
                default: {
                    Bits4& to = io_.builtin_outputs[l.builtin];
                    for (uint32_t c = 0; c < std::min(l.count, 4u); ++c) to[c] = words[c];
                    break;
                }
            }
        }
    }
}

}  // namespace nue::legacy::spirv::detail
