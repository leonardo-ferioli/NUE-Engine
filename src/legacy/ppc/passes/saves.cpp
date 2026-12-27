// Which lines belong to an instruction is asked of the translator itself: the function is written once more, with the guest's instruction above its lines (the option
// `comments`), and the parts of it are put together again. So this knows nothing about how a store is written.
#include "passes/saves.hpp"
#include "passes/line.hpp"
#include "recomp/emitter.hpp"

#include <charconv>

namespace nue::legacy::ppc::tool::passes {
namespace {

std::string with_instructions(Unit& unit, const Function& f) {
    const bool comments = unit.options.comments;
    const size_t problems = unit.problems.size();
    unit.options.comments = true;
    std::string text = translate(unit, f);
    unit.options.comments = comments;
    unit.problems.resize(problems);                                     // they were counted the first time
    return text;
}

// The instructions of a helper that are not idle, as statements of the function that called it.
bool written_out(Unit& unit, const Function& f, uint32_t site, const std::vector<Insn>& code, const Kept& kept, std::string& out) {
    Emitter e(unit, f);
    for (const Insn& i : code) {
        if (kept.idle.contains({site, i.address})) continue;
        e.i = i;
        if (!emit_load_store(e) && !emit_integer(e) && !emit_system(e) && !emit_quantized(e) && !emit_vector_memory(e)) return false;
    }
    out += e.text;
    return true;
}
}  // namespace

bool leave_saves_out(Unit& unit, const Function& f, const Kept& kept, std::string& text) {
    if (kept.idle.empty() && kept.helpers.empty()) return true;
    const std::string whole = with_instructions(unit, f);
    const uint32_t end = f.address + f.size;
    // What stands after the last instruction, a jump to the function that follows, would be taken for a part of it.
    const uint32_t last = end - 4;
    if (kept.idle.contains({last, last}) || (kept.helpers.contains(last) && unit.insn(last).link())) return false;

    std::string out;
    out.reserve(whole.size());
    enum { Keep, Leave, Helper } what = Keep;
    uint32_t at = f.address, site = 0;
    const std::vector<Insn>* helper = nullptr;
    for (size_t begin = 0; begin < whole.size();) {
        size_t stop = whole.find('\n', begin);
        stop = stop == std::string::npos ? whole.size() : stop + 1;
        const std::string_view line = std::string_view(whole).substr(begin, stop - begin);
        begin = stop;
        if (line.starts_with("loc_")) {                                 // here is the instruction of that address
            uint32_t label = 0;
            if (std::from_chars(line.data() + 4, line.data() + line.size(), label, 16).ec != std::errc()) return false;
            at = label;
            what = Keep;
        } else if (line.starts_with("\t// ")) {
            const std::string_view instruction = line.substr(4, line.size() - 5);
            while (at < end && tool::text(unit.insn(at)) != instruction) at += 4;                          // words between two functions have no text
            if (at >= end) return false;
            const auto h = kept.helpers.find(at);
            helper = h == kept.helpers.end() ? nullptr : &h->second;
            what = helper ? Helper : kept.idle.contains({at, at}) ? Leave : Keep;
            site = at;
            at += 4;
            if (!unit.options.comments) continue;
        } else if (line.starts_with('\t')) {
            if (what == Leave) continue;
            if (what == Helper) {
                const bool jump = line.find("PPC_TAIL_CALL_FUNC(") != std::string_view::npos;
                if (jump && line.find("PPC_LOOP") != std::string_view::npos) return false;
                if (jump || line.find("PPC_CALL_FUNC(") != std::string_view::npos) {
                    if (!written_out(unit, f, site, *helper, kept, out)) return false;
                    if (jump) out += "\treturn;\n";
                    continue;
                }
                if (line.find("PPC_LOOP()") != std::string_view::npos) continue;                           // the helper lies before the function. Nothing goes round here
            }
        }
        out += line;
    }
    text = std::move(out);
    return true;
}

}  // namespace nue::legacy::ppc::tool::passes
