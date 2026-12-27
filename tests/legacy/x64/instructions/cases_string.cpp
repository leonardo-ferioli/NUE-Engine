// The string family (src/legacy/x64/recomp/emit_string.cpp): movs stos lods cmps scas in every width, alone and with both repeat prefixes. The harness gives them up to 31
// elements, both directions, and a quarter of the time a destination 0 to 7 bytes above the source, less than an element for the wide ones.
#include "cases.hpp"

#include "recomp/families.h"
#include "recomp/output.h"

#include <utility>

namespace nue::x64test {
namespace {

void add_bytes(Cases& c, std::vector<uint8_t> code) { c.all.push_back({std::move(code), CaseOptions{}}); }

// Two forms cannot run here: addresses of 32 bits, because the memory of the cases is above 4 GiB, and a source in the thread's segment. Their helpers are run by
// test_atomic.cpp; what is left is that the tool asks for the right one. `wanted` is the whole line it writes.
void check_text(Cases& c, std::vector<uint8_t> code, const std::string& wanted, bool plain_memory = false) {
    x64recomp::register_all_families();
    x64recomp::Program program;
    program.image.name = "guest";
    program.image.memory = std::move(code);
    program.image.sections.assign(1, {"code", 0, program.image.memory.size(), true, false, true});
    x64recomp::Function function;
    function.plain_memory = plain_memory;
    x64recomp::Step step;
    x64recomp::Decoded decoded;
    x64recomp::Output out;
    bool known = x64recomp::decode(program.image, 0, decoded);
    if (known) {
        x64recomp::Emit e(program, function, step, decoded, out);
        known = x64recomp::registry().emit(e);
    }
    if (known && out.problems.empty() && out.text == "    " + wanted + "\n") return;
    ++c.refused;
    std::printf("%s: the tool writes \"%s\", not \"%s\"\n", known ? x64recomp::text_of(decoded).c_str() : "an instruction that is not known", out.text.c_str(), wanted.c_str());
}

}  // namespace

void add_cases(Cases& c) {
    for (const uint8_t opcode : {0xA4, 0xAA, 0xAC, 0xA6, 0xAE}) {              // movs stos lods cmps scas of bytes; one more is the form for the other widths
        const uint8_t wide = uint8_t(opcode + 1);
        for (const int prefix : {0, 0xF3, 0xF2}) {                             // F3 is rep and repe. F2 is repne, and for the three that compare nothing the same as rep
            const auto with = [&](std::initializer_list<uint8_t> rest) {
                std::vector<uint8_t> code;
                if (prefix) code.push_back(uint8_t(prefix));
                code.insert(code.end(), rest);
                add_bytes(c, std::move(code));
            };
            with({opcode});
            with({0x66, wide});
            with({wide});
            with({0x48, wide});
        }
    }
    add_bytes(c, {0x2E, 0xF3, 0xA4});                                          // cs: rep movsb. Only fs and gs mean something
    add_bytes(c, {0xF3, 0x66, 0x48, 0xA5});                                    // rep movsq: with REX.W the prefix 66 counts for nothing

    check_text(c, {0x67, 0xA5}, "x64_movs<uint32_t, uint32_t>(c, 0);");
    check_text(c, {0x67, 0xF3, 0xA4}, "x64_rep_movs<uint8_t, uint32_t>(c, 0, true);");
    check_text(c, {0x67, 0xF3, 0x48, 0xAB}, "x64_rep_stos<uint64_t, uint32_t>(c, true);");
    check_text(c, {0x67, 0xF3, 0xAC}, "x64_rep_lods<uint8_t, uint32_t>(c, 0);");
    check_text(c, {0x67, 0xF3, 0xA6}, "x64_rep_cmps<uint8_t, uint32_t, true>(c, 0, 0x8d5);");
    check_text(c, {0x67, 0xF2, 0xAE}, "x64_rep_scas<uint8_t, uint32_t, false>(c, 0x8d5);");
    check_text(c, {0x64, 0xF3, 0xA4}, "x64_rep_movs<uint8_t, uint64_t>(c, c.fs_base, true);");
    check_text(c, {0x65, 0xAD}, "x64_lods<uint32_t, uint64_t>(c, c.gs_base);");
    check_text(c, {0x64, 0xA7}, "x64_cmps<uint32_t, uint64_t>(c, c.fs_base, 0x8d5);");
    check_text(c, {0x64, 0xF3, 0xAA}, "x64_rep_stos<uint8_t, uint64_t>(c, true);");                     // the destination has no segment
    check_text(c, {0x64, 0xAE}, "x64_scas<uint8_t, uint64_t>(c, 0x8d5);");
    check_text(c, {0xF3, 0xA4}, "x64_rep_movs<uint8_t, uint64_t>(c, 0, false);", true);                 // a function listed in plain_memory: no fence
}

}  // namespace nue::x64test
