// Switches: the indirect jumps that go through a table (program.h). Package x64-analyse-control writes the search in the code. What the configuration lists works now.
#include "program.h"

#include <algorithm>

namespace nue::x64recomp {

std::vector<uint64_t> find_jump_tables(Program& program, Function& function) {
    std::vector<uint64_t> found;
    const Image& image = program.image;
    for (Step& s : function.steps) {
        if (s.flow != Flow::TailIndirect || s.import) continue;
        const auto& manual = program.config.jump_tables;
        const auto it = std::find_if(manual.begin(), manual.end(), [&](const ManualJumpTable& m) { return m.jump == s.rva; });
        if (it == manual.end()) continue;
        JumpTable t;
        t.jump = s.rva;
        t.table = it->table;
        t.bounded = true;
        t.kind = it->kind == "absolute" ? JumpTable::Absolute64 : it->kind == "image" ? JumpTable::ImageRelative32 : JumpTable::Relative32;
        const uint64_t bytes = t.kind == JumpTable::Absolute64 ? 8 : 4;
        for (uint32_t i = 0; i < it->count; ++i) {
            uint64_t target = kNone;
            if (int32_t word; bytes == 4 && image.read(t.table + 4 * uint64_t(i), word)) target = (t.kind == JumpTable::Relative32 ? t.table : 0) + int64_t(word);
            if (uint64_t word; bytes == 8 && image.read(t.table + 8 * uint64_t(i), word)) target = word - image.preferred_base;
            if (!image.executable(target)) { program.problem(s.rva, "entry %u of the jump table in the configuration is not code", i); continue; }
            t.targets.push_back(target);
        }
        s.flow = Flow::Switch;
        program.data_in_code.push_back({t.table, t.table + bytes * it->count});
        found.insert(found.end(), t.targets.begin(), t.targets.end());
        const auto known = std::find_if(function.tables.begin(), function.tables.end(), [&](const JumpTable& k) { return k.jump == t.jump; });
        if (known == function.tables.end()) function.tables.push_back(std::move(t));
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

}  // namespace nue::x64recomp
