// The results of a console, line by line, where NUE_PS3AUTOTESTS names a checkout of https://github.com/RPCS3/ps3autotests (GPL-2.0: it stays where it is). Skipped without it.
//
//   spu_alu, spu_fpu    "fma     ([04],[02],[13]) -> 00000000 ...": the numbers of the operands in the lists of reference_recorded.hpp. Singles are shown as the upper half of a double
//   spu_generic         "spu_add( (vec_uint4_t)(...), (vec_uint4_t)(...)) = (vec_uint4_t)(...)": functions of the C compiler, each of which is one instruction or two
//
// Some lines are damaged in the files. A line that cannot be read is counted and left out; so many would fail the test that a reader that understands nothing does not pass.
#include "nue_test.h"
#include "reference_recorded.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <utility>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;
namespace fs = std::filesystem;

namespace {
using isa::Op;
struct Count { size_t lines = 0, damaged = 0, wrong = 0; };

const Case* find(std::string_view name) {
    static const std::map<std::string, const Case*, std::less<>> all = [] {
        std::map<std::string, const Case*, std::less<>> m;
        for (const Case& c : cases()) m.emplace(c.name(), &c);
        return m;
    }();
    const auto at = all.find(name);
    return at == all.end() ? nullptr : at->second;
}
SPURegister result(const Case& c, const SPURegister& a, const SPURegister& b, const SPURegister& t, int32_t imm) { SPURegister r{}, f{}; c.run(r, f, a, b, t, imm); return r; }
SPURegister result(Op op, const SPURegister& a, const SPURegister& b = {}, const SPURegister& t = {}, int32_t imm = 0) { return result(case_of(op), a, b, t, imm); }

// Hexadecimal digits of a register; what stands between them is left out.
bool read_register(std::string_view text, SPURegister& r) {
    Quad q;
    size_t digits = 0;
    for (const char c : text) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) { if (c == ' ' || c == ',' || c == '.') continue; return false; }
        if (digits == 32) return false;
        q.b[digits / 2] = uint8_t(q.b[digits / 2] << 4 | d);
        ++digits;
    }
    r = reference::reg(q);
    return digits == 32;
}
bool read_number(std::string_view text, int64_t& n) {
    while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
    if (text.empty()) return false;
    const std::string s(text);
    char* end = nullptr;
    const bool hex = s.starts_with("0x");
    n = hex ? int64_t(std::strtoull(s.c_str() + 2, &end, 16)) : std::strtoll(s.c_str(), &end, 10);
    return !*end;
}
void wrong(Count& n, const std::string& line, const SPURegister& r) {
    if (n.wrong++ < 5) std::printf("  %.300s\n    gives %s\n", line.c_str(), hex(r).c_str());
}

// ---- spu_alu and spu_fpu
SPURegister shown(const SPURegister& r) {                               // each word went through fesd, and its upper half was printed
    SPURegister s;
    for (int n = 0; n < 4; ++n) s.u32[n] = result(Op::fesd, words(r.u32[n], 0, 0, 0)).u32[3];
    return s;
}
bool read_indexed(const std::string& line, bool fpu, Count& n) {
    const size_t open = line.find('('), close = line.find(") -> ");
    if (open == std::string::npos || close == std::string::npos) return false;
    std::string name = line.substr(0, open);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name == "rotmi") name = "roti";                                 // which is what the program ran there
    const Case* c = find(name);
    SPURegister want;
    if (!c || !read_register(std::string_view(line).substr(close + 5), want)) return false;
    const bool doubles = is_double(*c), integers = !fpu || c->op == Op::csflt || c->op == Op::cuflt;
    const Set set = doubles ? kDoubles : integers ? kInts : kFloats;
    const int count = operands(*c);
    SPURegister in[3] = {};
    int32_t imm = 0;
    std::string_view rest = std::string_view(line).substr(open + 1, close - open - 1);
    for (int place = 0; !rest.empty(); ++place) {
        const size_t comma = rest.find(',');
        std::string_view one = rest.substr(0, comma);
        rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
        int64_t v;
        if (one.starts_with('[')) {
            if (place >= count || !one.ends_with(']') || !read_number(one.substr(1, one.size() - 2), v) || v < 0 || size_t(v) >= size_of(set)) return false;
            in[place] = operand(set, size_t(v), place, count);
        } else {
            if (!read_number(one, v)) return false;
            imm = c->shape() == isa::Shape::TAF ? 155 - int32_t(v) : c->shape() == isa::Shape::TAS ? 173 - int32_t(v) : int32_t(v);
        }
    }
    SPURegister r = result(*c, in[0], in[1], in[2], imm);
    if (fpu && !doubles && c->shape() != isa::Shape::TAS) r = shown(r);
    ++n.lines;
    if (!same(r, want)) wrong(n, line, r);
    return true;
}

// ---- spu_generic
struct Value { char type = 0; bool whole = false; SPURegister r{}; int64_t n = 0; int size = 0; };             // `whole`: a register, else a number of `size` bytes
// f single, d double, and by the size of an element B H W Q without a sign, b h w q with one
char type_of(std::string_view t, bool& vector) {
    static const std::map<std::string, char, std::less<>> all = {
        {"float4", 'f'}, {"double2", 'd'}, {"uchar16", 'B'}, {"char16", 'b'}, {"ushort8", 'H'}, {"short8", 'h'}, {"uint4", 'W'}, {"int4", 'w'}, {"ullong2", 'Q'}, {"llong2", 'q'}, {"float", 'f'}, {"double", 'd'},
        {"char", 'B'}, {"uint8", 'B'}, {"int8", 'b'}, {"uint16", 'H'}, {"int16", 'h'}, {"uint32", 'W'}, {"int32", 'w'}, {"uint64", 'Q'}, {"int64", 'q'}};
    vector = t.starts_with("vec_");
    if (vector) t.remove_prefix(4);
    if (t.ends_with("_t")) t.remove_suffix(2);
    const auto at = all.find(t);
    return at == all.end() ? 0 : at->second;
}
int size_of_type(char t) { return t == 'B' || t == 'b' ? 1 : t == 'H' || t == 'h' ? 2 : t == 'W' || t == 'w' || t == 'f' ? 4 : 8; }
// "(type)value" at the beginning of `text`, which loses it. After a list in decimal the same follows in brackets, by its bits.
bool read_value(std::string_view& text, Value& v) {
    while (text.starts_with(' ') || text.starts_with(',')) text.remove_prefix(1);
    const size_t close = text.find(')');
    if (!text.starts_with('(') || close == std::string_view::npos) return false;
    v.type = type_of(text.substr(1, close - 1), v.whole);
    if (!v.type) return false;
    text.remove_prefix(close + 1);
    size_t end = 0;
    if (text.starts_with('(')) {
        end = text.find(')');
        if (end == std::string_view::npos) return false;
        ++end;
    } else {
        while (end < text.size() && !std::strchr(",) [", text[end])) ++end;
    }
    std::string_view body = text.substr(0, end);
    text.remove_prefix(end);
    const bool bits = text.starts_with('[');
    if (bits) {
        end = text.find(']');
        if (end == std::string_view::npos) return false;
        body = text.substr(1, end - 1), text.remove_prefix(end + 1);
    } else if (body.starts_with('(')) {
        body = body.substr(1, body.size() - 2);
    }
    v.size = size_of_type(v.type);
    if (v.whole) return read_register(body, v.r);
    return read_number(bits ? "0x" + std::string(body) : std::string(body), v.n);
}
SPURegister everywhere(int64_t n, int size) {                           // a number in every element of that size
    uint64_t v = uint64_t(n) & (size == 8 ? ~0ull : (1ull << (size * 8)) - 1);
    for (int s = size; s < 8; s *= 2) v |= v << (s * 8);
    return pair(v, v);
}
struct Function { const char* name; const char* types; Op op; bool swapped; };                                  // of the first operand; "": any
const Function kFunctions[] = {
    {"add", "f", Op::fa, false}, {"add", "d", Op::dfa, false}, {"add", "Hh", Op::ah, false}, {"add", "Ww", Op::a, false}, {"sub", "f", Op::fs, false}, {"sub", "d", Op::dfs, false},
    {"sub", "Hh", Op::sfh, true}, {"sub", "Ww", Op::sf, true}, {"mul", "f", Op::fm, false}, {"mul", "d", Op::dfm, false}, {"madd", "f", Op::fma, false}, {"madd", "d", Op::dfma, false},
    {"madd", "h", Op::mpya, false}, {"msub", "f", Op::fms, false}, {"msub", "d", Op::dfms, false}, {"nmsub", "f", Op::fnms, false}, {"nmsub", "d", Op::dfnms, false}, {"nmadd", "d", Op::dfnma, false},
    {"addx", "", Op::addx, false}, {"subx", "", Op::sfx, true}, {"genc", "", Op::cg, false}, {"gencx", "", Op::cgx, false}, {"genb", "", Op::bg, true}, {"genbx", "", Op::bgx, true},
    {"mhhadd", "h", Op::mpyhha, false}, {"mhhadd", "H", Op::mpyhhau, false}, {"mule", "h", Op::mpyhh, false}, {"mule", "H", Op::mpyhhu, false}, {"mulo", "h", Op::mpy, false}, {"mulo", "H", Op::mpyu, false},
    {"mulh", "", Op::mpyh, false}, {"mulsr", "", Op::mpys, false}, {"cmpeq", "f", Op::fceq, false}, {"cmpeq", "Bb", Op::ceqb, false}, {"cmpeq", "Hh", Op::ceqh, false}, {"cmpeq", "Ww", Op::ceq, false},
    {"cmpgt", "f", Op::fcgt, false}, {"cmpgt", "B", Op::clgtb, false}, {"cmpgt", "b", Op::cgtb, false}, {"cmpgt", "H", Op::clgth, false}, {"cmpgt", "h", Op::cgth, false}, {"cmpgt", "W", Op::clgt, false},
    {"cmpgt", "w", Op::cgt, false}, {"cmpabseq", "", Op::fcmeq, false}, {"cmpabsgt", "", Op::fcmgt, false}, {"cntb", "", Op::cntb, false}, {"cntlz", "", Op::clz, false}, {"gather", "Wwf", Op::gb, false},
    {"gather", "Hh", Op::gbh, false}, {"gather", "Bb", Op::gbb, false}, {"maskb", "", Op::fsmb, false}, {"maskh", "", Op::fsmh, false}, {"maskw", "", Op::fsm, false}, {"sel", "", Op::selb, false},
    {"shuffle", "", Op::shufb, false}, {"and", "", Op::and_, false}, {"andc", "", Op::andc, false}, {"or", "", Op::or_, false}, {"orc", "", Op::orc, false}, {"xor", "", Op::xor_, false}, {"nand", "", Op::nand, false},
    {"nor", "", Op::nor, false}, {"eqv", "", Op::eqv, false}, {"orx", "", Op::orx, false}, {"absd", "", Op::absdb, false}, {"avg", "", Op::avgb, false}, {"sumb", "", Op::sumb, false}, {"frest", "", Op::frest, false},
    {"frsqest", "", Op::frsqest, false}, {"re", "", Op::frest, false}, {"rsqrte", "", Op::frsqest, false}, {"roundtf", "", Op::frds, false}, {"rl", "Hh", Op::roth, false}, {"rl", "Ww", Op::rot, false},
    {"rlmask", "Hh", Op::rothm, false}, {"rlmask", "Ww", Op::rotm, false}, {"rlmaska", "Hh", Op::rotmah, false}, {"rlmaska", "Ww", Op::rotma, false}, {"sl", "Hh", Op::shlh, false}, {"sl", "Ww", Op::shl, false},
    {"rlqw", "", Op::rotqbi, false}, {"rlqwbyte", "", Op::rotqby, false}, {"rlqwbytebc", "", Op::rotqbybi, false}, {"rlmaskqw", "", Op::rotqmbi, false}, {"rlmaskqwbyte", "", Op::rotqmby, false},
    {"rlmaskqwbytebc", "", Op::rotqmbybi, false}, {"slqw", "", Op::shlqbi, false}, {"slqwbyte", "", Op::shlqby, false}, {"slqwbytebc", "", Op::shlqbybi, false}, {"convts", "", Op::cflts, false},
    {"convtu", "", Op::cfltu, false}, {"convtf", "w", Op::csflt, false}, {"convtf", "W", Op::cuflt, false}, {"extend", "b", Op::xsbh, false}, {"extend", "h", Op::xshw, false}, {"extend", "w", Op::xswd, false},
    {"extend", "f", Op::fesd, false}};
bool read_call(const std::string& line, Count& n, size_t& others) {
    const size_t open = line.find('('), equals = line.find(" = ");
    if (open == std::string::npos || equals == std::string::npos) return false;
    const std::string name = line.substr(4, open - 4);
    if (name == "splats" || name == "extract" || name == "promote") { ++others; return true; }                  // nothing of an instruction's
    std::string_view in = std::string_view(line).substr(open + 1, equals - open - 1), out = std::string_view(line).substr(equals + 3);
    std::vector<Value> v;
    while (in.starts_with(' ') || in.starts_with(',')) in.remove_prefix(1);
    while (in.starts_with('(')) {
        Value one;
        if (!read_value(in, one)) return false;
        v.push_back(one);
        while (in.starts_with(' ') || in.starts_with(',')) in.remove_prefix(1);
    }
    Value want;
    if (in != ")" || v.empty() || !read_value(out, want) || !want.whole) return false;

    SPURegister r;
    if (name == "insert") {                                             // a scalar into an element: the control word, and shufb
        if (v.size() != 3 || v[0].whole || !v[1].whole) return false;
        const Op control = v[0].size == 1 ? Op::cbx : v[0].size == 2 ? Op::chx : v[0].size == 4 ? Op::cwx : Op::cdx;
        const SPURegister scalar = v[0].size == 8 ? pair(uint64_t(v[0].n), 0) : words(uint32_t(v[0].n), 0, 0, 0);
        r = result(Op::shufb, scalar, v[1].r, result(control, words(uint32_t(v[2].n) * uint32_t(v[0].size), 0, 0, 0)));
    } else {
        const char type = v[0].whole || v.size() == 1 ? v[0].type : v[1].type;
        const Function* f = nullptr;
        for (const Function& x : kFunctions) if (name == x.name && (!*x.types || std::strchr(x.types, type))) { f = &x; break; }
        if (!f) return false;
        const Case& c = case_of(f->op);
        if (c.shape() == isa::Shape::TAF || c.shape() == isa::Shape::TAS) {
            if (v.size() != 2) return false;
            if (v[1].n < 0 || v[1].n > 127) { ++others; return true; }  // no scale of the instruction: the compiler wrote other code
            r = result(f->op, v[0].r, {}, {}, (c.shape() == isa::Shape::TAF ? 155 : 173) - int32_t(v[1].n));
        } else {
            if (int(v.size()) != operands(c)) return false;
            int size = 4;                                               // a number is in every element, of the size of the other operand's
            for (const Value& x : v) if (x.whole) { size = x.size < 4 ? x.size : 4; break; }
            SPURegister a[3] = {};
            for (size_t k = 0; k < v.size(); ++k) a[k] = v[k].whole ? v[k].r : everywhere(v[k].n, size);
            if (f->swapped) std::swap(a[0], a[1]);
            r = result(c, a[0], a[1], a[2], 0);
            if (name == "re" || name == "rsqrte") r = result(Op::fi, a[0], r);
        }
    }
    ++n.lines;
    if (!same(r, want.r)) wrong(n, line, r);
    return true;
}
void compare(const fs::path& folder) {
    const uint32_t before = spu_host_mode_enter();
    int found = 0;
    for (const char* file : {"spu_alu/_spu_alu.expected", "spu_fpu/_spu_fpu.expected", "spu_generic/spu_test.expected"}) {
        std::ifstream in(folder / file, std::ios::binary);
        if (!in) { std::printf("  %s is not there\n", file); continue; }
        ++found;
        const bool generic = std::string_view(file).starts_with("spu_generic");
        Count n;
        size_t others = 0;
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty() || (generic && !line.starts_with("spu_"))) continue;
            if (!(generic ? read_call(line, n, others) : read_indexed(line, std::string_view(file).starts_with("spu_fpu"), n))) ++n.damaged;
        }
        std::printf("  %s: %zu results, %zu differ, %zu lines damaged, %zu of something else\n", file, n.lines, n.wrong, n.damaged, others);
        CHECK_EQ(n.wrong, size_t(0));
        CHECK(n.lines > 80000 && n.damaged < 60);
    }
    spu_host_mode_leave(before);
    CHECK_EQ(found, 3);
}
}  // namespace

// The readers, on lines of our own: right ones, wrong ones and damaged ones.
TEST_CASE(readers) {
    Count n;
    size_t others = 0;
    CHECK(read_indexed("ai      ([04],-512) -> fffffe04 fffffe04 fffffe04 fffffe04", false, n));
    CHECK(read_indexed("fa      ([02],[02]) -> 40000000 40000000 3ff00000 3ff00000", true, n));
    CHECK(read_indexed("dfa     ([02],[02]) -> 4000000000000000 3ff0000000000000", true, n));
    CHECK(read_call("spu_sub( (uint32_t)0x00000001, (vec_uint4_t)(00000001, 00000002, 00000000, 00000000)) = (vec_uint4_t)(00000000, ffffffff, 00000001, 00000001)", n, others));
    CHECK(read_call("spu_convts( (vec_float4_t)(1f, -1f, 1f, 0f)[3f800000.bf800000.3f800000.00000000], (uint32_t)1 ) = (vec_int4_t)(00000002, fffffffe, 00000002, 00000000)", n, others));
    CHECK(read_call("spu_insert( (uint8_t)0x02, (vec_uchar16_t)ff000000ffff000000ffffff000000ff, (int32_t)5 ) = (vec_uchar16_t)ff000000ff02000000ffffff000000ff", n, others));
    CHECK_EQ(n.lines, size_t(6));
    CHECK_EQ(n.wrong, size_t(0));
    std::printf("  one line with a wrong result:\n");
    CHECK(read_indexed("a       ([01],[01]) -> 00000003 00000002 00000001 00000001", false, n));
    CHECK_EQ(n.wrong, size_t(1));
    CHECK(!read_indexed("a       ([01],[0 -> 00000002 00000002 00000001 00000001", false, n));
    CHECK(!read_indexed("a       ([01],[01]) -> 00000002 0000", false, n));
    CHECK(!read_call("spu_add( (vec_uint4_t)(00000000, 0000(vec_uint4_t)(00000000, 00000000, 00000000, 00000000)) = (vec_uint4_t)(00000000, 00000000, 00000000, 00000000)", n, others));
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("[ test] readers\n");
    readers();
    const char* where = std::getenv("NUE_PS3AUTOTESTS");
    if (where && *where) {
        fs::path folder = where;
        if (fs::is_directory(folder / "tests/cpu")) folder /= "tests/cpu";
        std::printf("[ test] recorded\n");
        compare(folder);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    if (nue_test::failures()) return 1;
    if (where && *where) return 0;
    std::printf("skipped: NUE_PS3AUTOTESTS does not name a checkout of ps3autotests\n");
    return 77;
}
