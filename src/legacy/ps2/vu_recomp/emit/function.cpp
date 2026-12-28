// One program as a C++ function: its blocks, how they follow each other, and the places where it can leave the translation.
#include "emit/text.hpp"

namespace nue::legacy::ps2::vu_recomp {

namespace {

// ---------------------------------------------------------------------------------------------------- the table of places
void emit_state(std::string& out, const Pipeline& p) {
    Text t;
    const auto number = [&](const char* name, unsigned v) { if (v) t.add("%s.%s = %u", t.text.empty() ? "" : ", ", name, v); };
    bool any = false;
    for (const RegisterSet& w : p.written) any = any || w.vf[0] || w.vf[1] || w.vi;
    if (any) {
        t.add(".written = {");
        for (unsigned n = 0; n < 3; ++n) {
            const RegisterSet& w = p.written[n];
            t.add("%s{{0x%llXull, 0x%llXull}, 0x%X}", n ? ", " : "", static_cast<unsigned long long>(w.vf[0]), static_cast<unsigned long long>(w.vf[1]), unsigned(w.vi));
        }
        t.add("}");
    }
    number("mac", p.mac);
    number("sticky", p.sticky);
    number("clip", p.clip);
    number("q", p.q);
    number("p", p.p);
    number("last", p.last);
    number("chain", p.chain);
    number("chain_length", p.chain_length);
    if (p.kicked) t.add("%s.kicked = true", t.text.empty() ? "" : ", ");
    if (p.sets[0] != kNoSet || p.sets[1] != kNoSet || p.sets[2] != kNoSet || p.sets[3] != kNoSet)
        t.add("%s.sets = {0x%X, 0x%X, 0x%X, 0x%X}", t.text.empty() ? "" : ", ", unsigned(p.sets[0]), unsigned(p.sets[1]), unsigned(p.sets[2]), unsigned(p.sets[3]));
    if (!t.text.empty()) out += ", .state = {" + t.text + "}";
}

void emit_way(Text& out, const Place& place, bool jump, const Pipeline& state) {
    out.add("        {.at = 0x%X", unsigned(place.at));
    if (!jump) out.add(", .after = 0x%X", unsigned(place.after));
    if (place.last) out.add(", .last = true");
    if (jump) out.add(", .jump = true");
    emit_state(out.text, state);
    out.add("},\n");
}

// ---------------------------------------------------------------------------------------------------- pairs
constexpr const char* kSend = "        unit.registers = r;\n        f.kick_end = begin_packet(unit, m, f.packet, f.kick_begin);\n";

void emit_pair(Text& out, const Pair& p) {
    const Instruction& i = p.i;
    out.add("    {   // %04X  %s\n", unsigned(p.at), vu::text(i, p.at).c_str());
    emit_arrivals(out, p.node.arrivals, "        ");
    const bool kicking = p.node.before.kicked;
    if (kicking && i.lower == Lower::xgkick) out.add("%s", kSend);
    emit_lower_reads(out, p);
    if (i.conflict) out.line("const Vec4 before = r.vf[%u];", i.fd);
    emit_upper(out, p);
    if (i.conflict) {
        out.line("const Vec4 result = r.vf[%u];", i.fd);
        out.line("r.vf[%u] = before;", i.fd);
    }
    emit_lower(out, p);
    if (i.conflict) out.line("r.vf[%u] = result;", i.fd);
    if (kicking && i.lower != Lower::xgkick) out.add("%s", kSend);
    out.add("    }\n");
}

class Function {
public:
    Function(const Code& code, const Places& places, const Graph& graph) : code_(code), places_(places), graph_(graph), block_of_(graph.nodes().size(), 0) {
        for (unsigned n = 0; n < graph.nodes().size(); ++n) if (!graph.nodes()[n].follows) {
            block_of_[n] = unsigned(blocks_.size());
            blocks_.push_back(n);
        }
    }
    unsigned blocks() const { return unsigned(blocks_.size()); }

    void ways(Text& out) const {
        for (const unsigned n : blocks_) emit_way(out, places_.nodes()[graph_.nodes()[n].place].place, false, graph_.nodes()[n].before);
        for (const Leave& l : graph_.leaves()) emit_way(out, l.place, l.jump, l.state);
    }

    void block(Text& out, unsigned index) const {
        // The cycles until the last pair of the block has begun: as long as those are allowed, nobody has to count inside
        unsigned cycles = 0;
        for (unsigned n = blocks_[index];; n = unsigned(node(n).edges[0].node)) {
            cycles += node(n).cycles;
            if (!goes_on(n)) break;
        }
        out.add("b%u:\n    if (f.t + %u > limit) [[unlikely]] { way = %u; goto leave; }\n", index, cycles, index);
        unsigned elapsed = 0;
        for (unsigned n = blocks_[index];; n = unsigned(node(n).edges[0].node)) {
            const Node& here = node(n);
            const Place& place = places_.nodes()[here.place].place;
            elapsed += here.cycles;
            emit_pair(out, {code_.at(place.at), here, place.at, (place.after + 8) & code_.mask(), code_.mask(), code_.unit(), elapsed});
            if (goes_on(n)) {
                emit_arrivals(out, here.edges[0].arrivals, "    ");
                continue;
            }
            out.add("    f.t += %u;\n", elapsed);
            if (here.edges.empty()) end(out, here, place);
            else follow(out, here);
            return;
        }
    }

private:
    const Node& node(unsigned n) const { return graph_.nodes()[n]; }
    bool goes_on(unsigned n) const { return node(n).edges.size() == 1 && node(n).edges[0].node >= 0 && node(unsigned(node(n).edges[0].node)).follows; }

    void end(Text& out, const Node& here, const Place& place) const {
        if (code_.at(place.at).lower == Lower::xgkick) out.add("    unit.registers = r;\n    f.kick_end = begin_packet(unit, m, f.packet, f.kick_begin);\n");
        out.add("    unit.set_next(0x%X);\n", unsigned(place.after));
        emit_arrivals(out, here.last_arrivals, "    ");
        out.add("    land(r, f);\n    unit.registers = r;\n    return uint32_t(f.t + %u);\n", here.rest - 1);
    }

    void go(Text& out, const Edge& e, const char* before) const {
        emit_arrivals(out, e.arrivals, before);
        if (e.node >= 0) {
            out.add("%sgoto b%u;\n", before, block_of_[size_t(e.node)]);
            return;
        }
        if (e.waits) out.add("%sf.wait = uint32_t(std::min<uint64_t>(wait - 1, 255));\n", before);
        if (e.kind == Edge::elsewhere) out.add("%sf.after = to;\n", before);
        out.add("%sway = %u;\n%sgoto leave;\n", before, blocks() + e.way, before);
    }

    void follow(Text& out, const Node& here) const {
        const std::vector<Edge>& edges = here.edges;
        if (edges[0].kind == Edge::taken) {
            out.add("    if (go) {\n");
            go(out, edges[0], "        ");
            out.add("    }\n");
            go(out, edges[1], "    ");
        } else if (edges[0].kind == Edge::landing) {
            out.add("    switch (to) {\n");
            for (const Edge& e : edges) {
                if (e.kind != Edge::landing) continue;
                out.add("    case 0x%X:\n", unsigned(e.landing_at));
                go(out, e, "        ");
            }
            out.add("    default: break;\n    }\n");
            go(out, edges.back(), "    ");
        } else {
            // The pair behind an XGKICK, which may have to wait for the packet before
            if (edges.size() > 1) {
                out.add("    if (f.kick_end > f.t + %u) [[unlikely]] {\n        [[maybe_unused]] const uint64_t wait = f.kick_end - f.t;\n        f.t = f.kick_end - 1;\n", here.natural);
                for (size_t n = 1; n < edges.size(); ++n) {
                    if (edges[n].cycles) out.add("        if (wait <= %u) {\n", edges[n].cycles);
                    go(out, edges[n], edges[n].cycles ? "            " : "        ");
                    if (edges[n].cycles) out.add("        }\n");
                }
                out.add("    }\n");
            }
            go(out, edges[0], "    ");
        }
    }

    const Code& code_;
    const Places& places_;
    const Graph& graph_;
    std::vector<unsigned> blocks_, block_of_;                    // the first node of each block; the block of each such node
};

}  // namespace

std::string emit_function(const std::string& name, const std::string& file, const Code& code, const Places& places, const Graph& graph, uint32_t start, unsigned* blocks) {
    const Function function(code, places, graph);
    *blocks = function.blocks();
    Text out;
    out.add("[[gnu::flatten]] uint32_t %s(VectorUnit& unit) {\n    static constexpr TranslatedProgram kProgram = {\"%s\", 0x%X};\n    static constexpr Way kWays[] = {\n", name.c_str(), file.c_str(), unsigned(start));
    function.ways(out);
    out.add("    };\n"
            "    VuRegisters r = unit.registers;\n"
            "    Flight f(r);\n"
            "    [[maybe_unused]] const DataMemory m = data_memory<%u>(unit);\n"
            "    [[maybe_unused]] const uint32_t top = unit.top, itop = unit.itop;\n"
            "    const uint64_t limit = unit.limit();\n"
            "    uint32_t way = 0;\n"
            "    [[maybe_unused]] uint32_t to = 0;\n"
            "    [[maybe_unused]] bool go = false;\n"
            "    if (!fits<%u>(unit)) goto leave;\n",
            code.unit(), code.unit());
    for (unsigned n = 0; n < function.blocks(); ++n) function.block(out, n);
    out.add("leave:\n    return run_on(unit, r, f, kProgram, kWays[way]);\n}\n");
    return std::move(out.text);
}

}  // namespace nue::legacy::ps2::vu_recomp
