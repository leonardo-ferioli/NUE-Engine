// Writes a guest of random functions for test_sequences.cpp: make_sequences <folder> sysv|win64. The same one every time on a machine; compilers take the
// random numbers of one call in different orders, so those of Windows are other functions than those of Linux.
//
// What the cases of instructions/ cannot show is what one instruction leaves for the next, and that is what --fast is about: registers that are newer in a
// variable than in the context when a helper, a call, a trap or a return comes; ways that join; loops; a register that a callee keeps, saves in one of several
// ways, or, written by hand, does not; flags that one function computes and another reads; the part of a function that a compiler moved away and that restores
// what the function saved.
//
//   <abi>.bin, <abi>.toml        the code and what the recompiler has to know of it: where functions begin, the tables of the switches
//   <abi>_functions.h            the functions that can be called: where they are, the status flags that have a value when they return, a word on what they are
#include "group_maker.hpp"

#include <string>
#include <vector>

using namespace nue::x64test;

namespace {

constexpr unsigned kFunctions = 250;

struct Made {
    Label label;
    uint32_t needs, gives;                   // status flags: those it reads from its caller, those that have a value when it returns
    uint32_t changes;                        // general registers that it should give back and does not
    unsigned level;
};

class ProgramMaker : public GroupMaker {
public:
    explicit ProgramMaker(bool sysv) {
        system_v = sysv;
        flags_dead_ = sysv;                  // Config::flags_dead_at_calls: one program with it, one without
        random.state = sysv ? 0x243F6A8885A308D3ull : 0x13198A2E03707344ull;
        constants = a.label();
    }
    void make(const std::string& path);

private:
    struct Frame { bool rbp = false; uint32_t pushed = 0, moved = 0, vectors = 0; unsigned bytes = 0; };
    struct Table { size_t jump; Label table; Label cases[4]; };
    struct Cold { Label label; uint32_t defined; };

    static constexpr unsigned kLocals = 32;  // bytes at the bottom of a frame
    uint32_t kept() const { return system_v ? 0xF020u : 0xF0E0u; }
    uint32_t kept_vectors() const { return system_v ? 0u : 0xFFC0u; }

    void function(unsigned level);
    void choose_frame();
    void prologue(bool keep_flags);
    void epilogue();
    void leave();
    void items(unsigned count, unsigned depth) { for (; count != 0; --count) item(depth); }
    void item(unsigned depth);
    void either(unsigned depth, bool both);
    void loop(unsigned depth);
    void choice(unsigned depth);
    void leave_early();
    void stop();
    void call_known();
    void call_by_address();
    void local();

    unsigned condition() { const unsigned c = random.below(16); want(kConditionReads[c / 2]); return c; }
    const Made* callee(bool clean) {         // of a lower level; `clean`: one that somebody may call who does not know it. Null: none was found
        for (unsigned tries = 0; tries < 20 && !made_.empty(); ++tries) {
            const Made& f = made_[random.below(unsigned(made_.size()))];
            if (f.level < level_ && (!clean || (f.changes == 0 && (!flags_dead_ || f.needs == 0)))) return &f;
        }
        return nullptr;
    }
    // Every entry of the list of functions: where it begins, for the recompiler.
    void begin(Label label) { a.align(16); a.bind(label); starts_.push_back(label); }

    bool flags_dead_ = true;
    std::vector<Made> made_;
    std::vector<Label> starts_;
    std::vector<Table> tables_;
    unsigned counters_ = 0;
    // of the function being written
    Frame frame_;
    std::vector<Cold> cold_;
    size_t first_table_ = 0;
    unsigned level_ = 0;
    bool calls_ = true;
    uint32_t gives_ = 0, changes_ = 0, changes_last_ = 0;          // changes_last_: by whoever returns in its place
};

void ProgramMaker::choose_frame() {
    const uint32_t some = uint32_t(random.next()) & kept(), half = uint32_t(random.next());
    const uint32_t some_vectors = uint32_t(random.next() & random.next()) & kept_vectors();
    frame_ = {};
    general = 0xFFFFu & ~kept() & ~(1u << kBx | 1u << kSp);
    vectors = 0xFFFFu & ~kept_vectors();
    changes_ = 0;
    switch (random.below(6)) {
    case 0: break;                                                                          // a leaf that needs no register to be kept
    case 1: frame_.pushed = some; break;
    case 2: frame_.moved = some; frame_.vectors = some_vectors; break;
    case 3: frame_.pushed = some & half; frame_.moved = some & ~half; frame_.vectors = some_vectors; break;
    case 4: frame_.rbp = true; frame_.pushed = some & half & ~(1u << kBp); frame_.vectors = some_vectors; break;
    default: general |= some; vectors |= some_vectors; changes_ = some; break;              // written by hand
    }
    general |= frame_.pushed | frame_.moved;
    vectors |= frame_.vectors;
    if (frame_.moved || frame_.vectors || random.one_in(4)) {
        frame_.bytes = kLocals;
        for (unsigned n = 0; n < 16; ++n) frame_.bytes += (frame_.moved >> n & 1) * 8 + (frame_.vectors >> n & 1) * 16;
        frame_.bytes = (frame_.bytes + 15) & ~15u;
    }
}

void ProgramMaker::prologue(bool keep_flags) {
    if (frame_.rbp) { op(OP(PUSH), {gpr(64, kBp)}); op(OP(MOV), {gpr(64, kBp), gpr(64, kSp)}); }
    for (unsigned n = 0; n < 16; ++n) if (frame_.pushed >> n & 1) op(OP(PUSH), {gpr(64, n)});
    if (!frame_.bytes) return;
    if (keep_flags) op(OP(LEA), {gpr(64, kSp), mem(8, ZYDIS_REGISTER_RSP, -int64_t(frame_.bytes))});
    else op(OP(SUB), {gpr(64, kSp), imm(frame_.bytes)});
    int64_t place = kLocals;
    for (unsigned n = 0; n < 16; ++n) {
        if (!(frame_.vectors >> n & 1)) continue;
        op(random.one_in(2) ? OP(MOVUPS) : OP(VMOVUPS), {mem(16, ZYDIS_REGISTER_RSP, place), xmm(n)});
        place += 16;
    }
    for (unsigned n = 0; n < 16; ++n) if (frame_.moved >> n & 1) { op(OP(MOV), {mem(8, ZYDIS_REGISTER_RSP, place), gpr(64, n)}); place += 8; }
}

void ProgramMaker::epilogue() {
    int64_t place = kLocals;
    for (unsigned n = 0; n < 16; ++n) {
        if (!(frame_.vectors >> n & 1)) continue;
        op(random.one_in(2) ? OP(MOVUPS) : OP(VMOVUPS), {xmm(n), mem(16, ZYDIS_REGISTER_RSP, place)});
        place += 16;
    }
    for (unsigned n = 0; n < 16; ++n) if (frame_.moved >> n & 1) { op(OP(MOV), {gpr(64, n), mem(8, ZYDIS_REGISTER_RSP, place)}); place += 8; }
    if (frame_.rbp && !frame_.pushed) { op(OP(LEAVE)); return; }
    if (frame_.bytes) {
        if (random.one_in(2)) op(OP(ADD), {gpr(64, kSp), imm(frame_.bytes)});
        else op(OP(LEA), {gpr(64, kSp), mem(8, ZYDIS_REGISTER_RSP, frame_.bytes)});
    }
    for (unsigned n = 16; n-- != 0;) if (frame_.pushed >> n & 1) op(OP(POP), {gpr(64, n)});
    if (frame_.rbp) op(OP(POP), {gpr(64, kBp)});
}

// The end of a way through the function: a return, or a jump to somebody who returns in its place.
void ProgramMaker::leave() {
    epilogue();
    const unsigned how = random.below(10);
    if (how == 0) {
        if (const Made* f = callee(false)) {
            want(f->needs);
            a.jump(f->label);
            gives_ &= f->gives;
            changes_last_ |= f->changes;
            return;
        }
    } else if (how == 1) {
        if (const Made* f = callee(true)) {
            want(f->needs);
            op(OP(LEA), {gpr(64, kAx), at(8, f->label)});
            op(OP(JMP), {gpr(64, kAx)});
            gives_ &= flags_dead_ ? 0u : f->gives;
            return;
        }
    } else if (how == 2) {
        op(OP(JMP), {mem(8, ZYDIS_REGISTER_RBX, kHost)});
        gives_ = 0;
        return;
    }
    a.ret();
    gives_ &= defined;
}

void ProgramMaker::item(unsigned depth) {
    const unsigned kind = random.below(100);
    if (kind < 60 || depth == 3) instruction();
    else if (kind < 71) group();
    else if (kind < 79) either(depth, false);
    else if (kind < 83) either(depth, true);
    else if (kind < 86) loop(depth);
    else if (kind < 88) choice(depth);
    else if (kind < 91) leave_early();
    else if (kind < 92) stop();
    else if (kind < 95) call_known();
    else if (kind < 97) call_by_address();
    else local();
}

void ProgramMaker::either(unsigned depth, bool both) {
    const Label other = a.label(), end = a.label();
    a.jump_if(Condition(condition()), other);
    const uint32_t before = defined;
    items(1 + random.below(4), depth + 1);
    const uint32_t after = defined;
    if (both) a.jump(end);
    a.bind(other);
    defined = before;
    if (both) items(1 + random.below(4), depth + 1);
    a.bind(end);
    defined &= after;
}

void ProgramMaker::loop(unsigned depth) {
    const unsigned times = 1 + random.below(depth == 0 ? 4 : 2), how = random.below(3), inside = 2 + random.below(5);
    if (how == 0) {                                                                         // the counter in memory: anything can happen in between
        const Operand counter = mem(4, ZYDIS_REGISTER_RBX, kCounters + 4 * int64_t(counters_));
        if (++counters_ > (kBlockBytes - kBlockMiddle - kCounters) / 4) wrong("more loops than counters");
        op(OP(MOV), {counter, imm(times)});
        const Label head = a.here();
        defined = 0;
        items(inside, depth + 1);
        op(OP(DEC), {counter});
        a.jump_if(kNotZero, head);
        return;
    }
    const unsigned n = how == 1 && may(1u << kCx) ? unsigned(kCx) : write();                // in a register, which nothing in between writes
    op(OP(MOV), {gpr(32, n), imm(times)});
    const uint32_t all = general;
    const bool calls = calls_;
    general &= ~(1u << n);
    calls_ = false;
    const Label head = a.here();
    defined = 0;
    items(inside, depth + 1);
    general = all;
    calls_ = calls;
    const size_t back = a.bytes.size() + 2 - a.place(head);
    if (n == kCx && back <= 128) { a.raw({0xE2, uint8_t(0 - back)}); return; }              // loop: rcx counts, and no flag changes
    op(OP(DEC), {gpr(32, n)});
    a.jump_if(kNotZero, head);
}

void ProgramMaker::choice(unsigned depth) {
    const unsigned index = write();
    unsigned base;
    do base = write(); while (base == index);
    Table t;
    t.table = a.label();
    for (Label& l : t.cases) l = a.label();
    op(OP(MOV), {gpr(32, index), gpr(32, read())});
    op(OP(AND), {gpr(32, index), imm(3)});
    op(OP(LEA), {gpr(64, base), at(8, t.table)});
    op(OP(MOVSXD), {gpr(64, index), mem(4, gpr_register(64, base), 0, gpr_register(64, index), 4)});
    op(OP(ADD), {gpr(64, index), gpr(64, base)});
    t.jump = a.bytes.size();
    op(OP(JMP), {gpr(64, index)});
    tables_.push_back(t);
    const Label end = a.label();
    const uint32_t before = defined;
    uint32_t after = ~0u;
    for (unsigned i = 0; i < 4; ++i) {
        a.bind(t.cases[i]);
        defined = before;
        items(1 + random.below(3), depth + 1);
        after &= defined;
        if (i != 3) a.jump(end);
    }
    a.bind(end);
    defined = after;
}

void ProgramMaker::leave_early() {
    const bool bare = !frame_.rbp && !frame_.pushed && !frame_.bytes;
    if (bare && random.one_in(3)) {                                                         // a jump to another function under a condition
        if (const Made* f = callee(false)) {
            const unsigned c = random.below(16);
            want(kConditionReads[c / 2] | f->needs);
            a.jump_if(Condition(c), f->label);
            gives_ &= f->gives;
            changes_last_ |= f->changes;
            return;
        }
    }
    const unsigned c = condition();
    if (random.one_in(2)) {                                                                 // the rest of this way lies elsewhere, as a function of its own
        cold_.push_back({a.label(), defined});
        a.jump_if(Condition(c), cold_.back().label);
        return;
    }
    const Label over = a.label();
    a.jump_if(Condition(c), over);
    const uint32_t before = defined;
    leave();
    a.bind(over);
    defined = before;
}

void ProgramMaker::stop() {
    const Label over = a.label();
    op(OP(CMP), {gpr(8, read()), imm(int8_t(random.next()))});
    const uint32_t before = defined;
    a.jump_if(kNotZero, over);
    op(random.one_in(2) ? OP(UD2) : OP(INT3));
    a.bind(over);
    defined = before;
}

void ProgramMaker::call_known() {
    const Made* f = calls_ ? callee(false) : nullptr;
    // A function that finds its frame by rbp cannot call one that does not give rbp back: `leave` would take whatever is there for the stack.
    if (!f || (frame_.rbp && (f->changes >> kBp & 1))) { instruction(); return; }
    want(f->needs);
    a.call(f->label);
    defined = f->gives;
    changes_ |= f->changes;
}

void ProgramMaker::call_by_address() {
    const Made* f = calls_ ? callee(true) : nullptr;
    if (calls_ && (!f || random.one_in(3))) { op(OP(CALL), {mem(8, ZYDIS_REGISTER_RBX, kHost)}); defined = 0; return; }
    if (!f) { instruction(); return; }
    want(f->needs);
    const unsigned n = write();
    op(OP(LEA), {gpr(64, n), at(8, f->label)});
    if (random.one_in(2)) op(OP(CALL), {gpr(64, n)});
    else { const Operand place = memory(8); op(OP(MOV), {place, gpr(64, n)}); op(OP(CALL), {place}); }
    defined = flags_dead_ ? 0u : f->gives;
}

void ProgramMaker::local() {
    if (!frame_.bytes) { instruction(); return; }
    const Operand place = mem(8, ZYDIS_REGISTER_RSP, int64_t(random.below(kLocals / 8)) * 8);
    switch (random.below(3)) {
    case 0: op(OP(MOV), {place, gpr(64, read())}); break;
    case 1: op(OP(MOV), {gpr(64, write()), place}); break;
    default: op(OP(ADD), {gpr(64, write()), place}); break;
    }
}

void ProgramMaker::function(unsigned level) {
    level_ = level;
    calls_ = true;
    gives_ = kFlagsAll;
    changes_last_ = 0;
    cold_.clear();
    first_table_ = tables_.size();
    choose_frame();
    const uint32_t all = general, all_vectors = vectors;
    const unsigned entered = random.below(16);
    const uint32_t needs = random.one_in(5) ? kConditionReads[entered / 2] : 0u;
    const Label label = a.label();
    begin(label);
    defined = needs;
    prologue(needs != 0);
    if (needs) {
        const Label over = a.label();
        const uint32_t before = defined;
        a.jump_if(Condition(entered), over);
        instruction();
        a.bind(over);
        defined &= before;
    }
    items(10 + random.below(25), 0);
    leave();
    for (size_t i = 0; i < cold_.size(); ++i) {                                             // one of them can have more
        const Cold cold = cold_[i];
        begin(cold.label);
        general = all;
        vectors = all_vectors;
        defined = cold.defined;
        calls_ = true;
        items(1 + random.below(6), 2);
        leave();
    }
    for (size_t i = first_table_; i < tables_.size(); ++i) {
        a.align(4);
        a.bind(tables_[i].table);
        for (const Label l : tables_[i].cases) a.relative_to(l, tables_[i].table);
    }
    const uint32_t saved = frame_.pushed | frame_.moved | (frame_.rbp ? 1u << kBp : 0u);
    made_.push_back({label, needs, gives_, (changes_ & ~saved) | changes_last_, level});
}

void save(const std::string& path, const void* data, size_t bytes) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(data, 1, bytes, f) != bytes || std::fclose(f) != 0) { std::printf("cannot write %s\n", path.c_str()); std::exit(1); }
}

void ProgramMaker::make(const std::string& path) {
    for (unsigned i = 0; i < kFunctions; ++i) function(i < kFunctions / 2 ? 0 : i < kFunctions * 4 / 5 ? 1 : 2);
    a.align(16);
    a.bind(constants);
    for (const float f : {1.5f, 2.25f, 1000.0f, 0.375f}) a.value(f);
    a.finish();

    char line[160];
    const char* const abi = system_v ? "sysv" : "win64";
    std::string list, toml = "raw = true\nchunk_bytes = 0x1000000\nabi = \"" + std::string(abi) + "\"\nflags_dead_at_calls = ";
    toml += flags_dead_ ? "true\nfunctions = [\n" : "false\nfunctions = [\n";
    for (const Label l : starts_) { std::snprintf(line, sizeof line, "    0x%zx,\n", a.place(l)); toml += line; }
    toml += "]\njump_tables = [\n";
    for (const Table& t : tables_) {
        std::snprintf(line, sizeof line, "    { jump = 0x%zx, table = 0x%zx, count = 4, kind = \"relative\" },\n", t.jump, a.place(t.table));
        toml += line;
    }
    toml += "]\n";
    unsigned different = 0;
    for (const bool u : used) different += u;
    std::snprintf(line, sizeof line, "// %zu with their cold parts, %zu tables, %u loops that count in memory\n", starts_.size(), tables_.size(), counters_);
    list = line;
    std::snprintf(line, sizeof line, "inline constexpr unsigned k_%s_instructions = %u, k_%s_different = %u;\n", abi, instructions, abi, different);
    list += line;
    std::snprintf(line, sizeof line, "inline constexpr Sequence k_%s[] = {\n", abi);
    list += line;
    for (const Made& f : made_) {
        std::snprintf(line, sizeof line, "    {0x%zx, 0x%x, \"level %u%s%s\"},\n", a.place(f.label), flags_dead_ ? 0u : f.gives, f.level,
                      f.needs ? ", reads flags of its caller" : "", f.changes ? ", does not give all registers back" : "");
        list += line;
    }
    list += "};\n";
    save(path + ".bin", a.bytes.data(), a.bytes.size());
    save(path + ".toml", toml.data(), toml.size());
    save(path + "_functions.h", list.data(), list.size());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const bool system_v = std::strcmp(argv[2], "sysv") == 0;
    ProgramMaker(system_v).make(std::string(argv[1]) + "/" + argv[2]);
    return 0;
}
