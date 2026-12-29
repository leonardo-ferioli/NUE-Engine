// Microsoft's exceptions over recompiled code: the unwinder, the list of the host's calls into the title, and the way of an exception from its throw to its
// handler (unwind_msvc.hpp, notes/msvc_exceptions.md). After Microsoft's "x64 exception handling"; what the document leaves open (where an epilogue is, when
// a handler is asked) follows what RtlVirtualUnwind answers for the functions of Windows itself, which the test compares again.
#include "unwind_msvc.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>
#include <utility>

namespace nue::legacy::x64::msvc {
namespace {

// ---------------------------------------------------------------------------------------------------- images
constexpr uint32_t kSizeOfImage = 80, kDirectories = 132, kExceptionDirectory = 160;           // from the start of the PE header of a 64-bit image

uint32_t pe_header(uint64_t base) {                  // its RVA; 0: there is none
    if (load<uint16_t>(base) != 0x5A4D) return 0;
    const uint32_t at = load<uint32_t>(base + 0x3C);
    if (at < 0x40 || at > kFirstSection - 0x108 || load<uint32_t>(base + at) != 0x4550 || load<uint16_t>(base + at + 24) != 0x20B) return 0;
    return at;
}
uint32_t pe_bytes(uint64_t base) { const uint32_t at = pe_header(base); return at ? load<uint32_t>(base + at + kSizeOfImage) : 0; }

// ---------------------------------------------------------------------------------------------------- unwind data
struct Unwind { uint32_t version, flags, prologue, count, frame, frame_offset, codes, after; };
constexpr uint32_t kTakesExceptions = 1, kCleans = 2, kChained = 4;

bool resolve(const Span& image, RuntimeFunction& e) {                      // an entry can say "as that other entry"
    for (int hops = 0; hops < 4; ++hops) {
        if (!(e.unwind & 1)) return true;
        if (!image.has(e.unwind & ~1u, sizeof e)) return false;
        e = load<RuntimeFunction>(image.base + (e.unwind & ~1u));
    }
    return false;
}

bool read_unwind(const Span& image, uint32_t rva, Unwind& u) {
    if (rva < kFirstSection || !image.has(rva, 4)) return false;
    const uint64_t at = image.base + rva;
    const uint32_t head = load<uint8_t>(at), frame = load<uint8_t>(at + 3);
    u = {head & 7, head >> 3, load<uint8_t>(at + 1), load<uint8_t>(at + 2), frame & 15, (frame >> 4) * 16, rva + 4, 0};
    u.after = u.codes + 2 * ((u.count + 1) & ~1u);
    return (u.version == 1 || u.version == 2) && image.has(u.codes, u.after - u.codes + (u.flags & kChained ? 12 : u.flags ? 4 : 0));
}

enum Operation : uint32_t { Push, AllocateFar, Allocate, SetFrame, Save, SaveFar, Epilogue, Spare, SaveVector, SaveVectorFar, MachineFrame };
struct Code { uint32_t at = 0, operation = 0, info = 0, value = 0; };       // at: the end of the instruction, from the start of the function

class Codes {
public:
    Codes(const Span& image, const Unwind& u) : image_(image), u_(u) {}
    bool good = true;                                // false after a code that is not known
    bool next(Code& c) {
        if (!good || i_ >= u_.count) return false;
        const uint32_t head = slot(0);
        c = {head & 0xFF, head >> 8 & 15, head >> 12, 0};
        uint32_t slots = 1;
        const auto near_by = [&](uint32_t unit) { slots = 2; c.value = slot(1) * unit; };
        const auto far_off = [&] { slots = 3; c.value = slot(1) | slot(2) << 16; };
        switch (c.operation) {
        case Push: case SetFrame: case MachineFrame: break;
        case Allocate: c.value = c.info * 8 + 8; break;
        case AllocateFar: if (c.info) far_off(); else near_by(8); break;
        case Save: near_by(8); break;
        case SaveVector: near_by(16); break;
        case SaveFar: case SaveVectorFar: far_off(); break;
        case Epilogue: good = u_.version == 2; break;
        default: good = false; break;
        }
        i_ += slots;
        good = good && i_ <= u_.count;
        return good;
    }

private:
    uint32_t slot(uint32_t k) const { return i_ + k < u_.count ? load<uint16_t>(image_.base + u_.codes + 2 * uint64_t(i_ + k)) : 0u; }
    const Span& image_;
    const Unwind& u_;
    uint32_t i_ = 0;
};

// Version 2 lists the epilogues, counted from the end of the function: the first code has their size, and says whether one ends the function.
bool in_listed_epilogue(const Span& image, const RuntimeFunction& entry, const Unwind& u, uint32_t place) {
    Codes codes(image, u);
    Code c;
    uint32_t size = 0;
    for (bool first = true; codes.next(c) && c.operation == Epilogue; first = false) {
        uint32_t back = c.at | c.info << 8;
        if (first) { size = c.at; back = c.info & 1 ? size : 0; }
        else if (!back) break;                       // it only fills the list up
        if (back && place - (entry.end - back) < size) return true;
    }
    return false;
}

bool leaves_function(const Span& image, const RuntimeFunction& entry, const Unwind& u, uint32_t target) {
    if (target - entry.begin < entry.end - entry.begin) return target == entry.begin && !(u.flags & kChained);       // it calls itself at its end
    RuntimeFunction other;
    if (!entry_at(image, target, other)) return true;
    const uint32_t start = start_of(image, entry);
    return start_of(image, other) != start || target == start;
}

// In an epilogue part of the frame is gone already: what is left of the instructions is done instead of the codes. They are few: add rsp or lea rsp, pops,
// and a return or a jump to another function.
bool finish_epilogue(const Span& image, const RuntimeFunction& entry, const Unwind& u, uint32_t place, Registers& r) {
    if (place >= entry.end || (u.version == 2 && !in_listed_epilogue(image, entry, u, place))) return false;
    uint64_t at = place;
    const auto byte = [&](uint32_t k) { return image.has(at + k) ? uint32_t(load<uint8_t>(image.base + at + k)) : 0u; };
    const auto near_by = [&](uint32_t k) { return int64_t(static_cast<int8_t>(byte(k))); };
    const auto far_off = [&](uint32_t k) { return int64_t(static_cast<int32_t>(byte(k) | byte(k + 1) << 8 | byte(k + 2) << 16 | byte(k + 3) << 24)); };
    uint64_t rsp = r.r[RSP];
    if (u.version == 1) {
        if (byte(0) == 0x48 && byte(1) == 0x83 && byte(2) == 0xC4) { rsp += uint64_t(near_by(3)); at += 4; }
        else if (byte(0) == 0x48 && byte(1) == 0x81 && byte(2) == 0xC4) { rsp += uint64_t(far_off(3)); at += 7; }
        else if ((byte(0) & 0xFE) == 0x48 && byte(1) == 0x8D) {
            const uint32_t from = (byte(0) & 1) << 3 | (byte(2) & 7), form = byte(2) & 0xF8;
            if (from && from == u.frame && form == 0x60) { rsp = r.r[from] + uint64_t(near_by(3)); at += 4; }
            else if (from && from == u.frame && form == 0xA0) { rsp = r.r[from] + uint64_t(far_off(3)); at += 7; }
        }
    }
    std::array<uint32_t, 16> popped;
    uint32_t pops = 0;
    for (; pops < popped.size(); ++pops) {
        if ((byte(0) & 0xF8) == 0x58) { popped[pops] = byte(0) & 7; at += 1; }
        else if ((byte(0) & 0xF0) == 0x40 && (byte(1) & 0xF8) == 0x58) { popped[pops] = (byte(0) & 1) << 3 | (byte(1) & 7); at += 2; }
        else break;
    }
    if (byte(0) == 0xF2) ++at;                       // bnd: the return is checked
    bool ends = false;
    switch (byte(0)) {
    case 0xC2: case 0xC3: ends = true; break;
    case 0xF3: ends = byte(1) == 0xC3; break;
    case 0xEB: ends = leaves_function(image, entry, u, uint32_t(at + 2 + uint64_t(near_by(1)))); break;
    case 0xE9: ends = leaves_function(image, entry, u, uint32_t(at + 5 + uint64_t(far_off(1)))); break;
    case 0xFF: ends = byte(1) == 0x25; break;        // through the table of imports
    default: ends = (byte(0) & 0xF8) == 0x48 && byte(1) == 0xFF && (byte(2) & 0x38) == 0x20; break;                  // through a register: a virtual function
    }
    if (!ends) return false;
    r.r[RSP] = rsp;
    for (uint32_t i = 0; i < pops; ++i, rsp += 8) if (popped[i] != RSP) r.r[popped[i]] = load<uint64_t>(rsp);
    r.r[RSP] = rsp;
    return true;
}

// Undoes the instructions of a prologue that were run: those up to `done` bytes after the start.
bool undo(const Span& image, const Unwind& u, uint32_t done, uint64_t frame, Registers& r, bool& interrupted) {
    Codes codes(image, u);
    for (Code c; codes.next(c);) {
        if (c.at > done) continue;
        const uint64_t saved = frame + c.value;
        switch (c.operation) {
        case Push: r.r[c.info] = load<uint64_t>(r.r[RSP]); r.r[RSP] += 8; break;
        case Allocate: case AllocateFar: r.r[RSP] += c.value; break;
        case SetFrame: r.r[RSP] = r.r[u.frame] - u.frame_offset; break;
        case Save: case SaveFar: r.r[c.info] = load<uint64_t>(saved); break;
        case SaveVector: case SaveVectorFar: r.x[c.info][0] = load<uint64_t>(saved); r.x[c.info][1] = load<uint64_t>(saved + 8); break;
        case MachineFrame:                           // the processor put it there, with an error code in front of it or not
            if (c.info) r.r[RSP] += 8;
            r.pc = load<uint64_t>(r.r[RSP]);
            r.r[RSP] = load<uint64_t>(r.r[RSP] + 24);
            interrupted = true;
            break;
        default: break;
        }
    }
    return codes.good;
}

}  // namespace

Span image_at(uint64_t address) {
    const X64Module* module = module_at(address);
    return module ? Span{*module->image, pe_bytes(*module->image)} : Span{};
}

std::string place_name(uint64_t address) {
    const X64Module* module = module_at(address);
    char text[96];
    std::snprintf(text, sizeof text, "%.64s%s%llx", module && module->name ? module->name : "", module ? "+" : "",
                  static_cast<unsigned long long>(module ? address - *module->image : address));
    return text;
}

bool entry_at(const Span& image, uint64_t rva, RuntimeFunction& out) {
    const uint32_t header = pe_header(image.base);
    if (!header || load<uint32_t>(image.base + header + kDirectories) <= 3) return false;
    const uint32_t table = load<uint32_t>(image.base + header + kExceptionDirectory), bytes = load<uint32_t>(image.base + header + kExceptionDirectory + 4);
    if (table < kFirstSection || !image.has(table, bytes)) return false;
    uint32_t low = 0, high = bytes / sizeof(RuntimeFunction);
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2;
        if (load<uint32_t>(image.base + table + uint64_t(middle) * sizeof(RuntimeFunction)) <= rva) low = middle + 1; else high = middle;
    }
    if (!low) return false;
    out = load<RuntimeFunction>(image.base + table + uint64_t(low - 1) * sizeof(RuntimeFunction));
    return rva < out.end;
}

uint32_t start_of(const Span& image, RuntimeFunction entry) {
    Unwind u;
    for (int hops = 0; hops < 32; ++hops) {
        if (!resolve(image, entry) || !read_unwind(image, entry.unwind, u)) return 0;
        if (!(u.flags & kChained)) return entry.begin;
        entry = load<RuntimeFunction>(image.base + u.after);
    }
    return 0;
}

bool virtual_unwind(const Span& image, RuntimeFunction entry, Registers& r, Function& out) {
    Unwind u;
    if (!resolve(image, entry) || !read_unwind(image, entry.unwind, u)) return false;
    const uint32_t place = uint32_t(r.pc - image.base);
    uint32_t done = place - entry.begin;
    out = {image, entry.begin, entry.end, entry.begin, place, r.r[RSP]};

    // Saved registers are found from the frame pointer once the prologue has set it, from the stack pointer until then.
    const bool in_body = done >= u.prologue || (u.flags & kChained);
    bool has_frame = u.frame && in_body;
    if (u.frame && !in_body) {
        Codes codes(image, u);
        for (Code c; codes.next(c);) has_frame = has_frame || (c.operation == SetFrame && done >= c.at);
    }
    if (has_frame) out.establisher = r.r[u.frame] - u.frame_offset;

    const bool epilogue = in_body && finish_epilogue(image, entry, u, place, r);
    bool interrupted = false;
    for (int hops = 0;; ++hops) {
        if (!epilogue && !undo(image, u, done, out.establisher, r, interrupted)) return false;
        if (!(u.flags & kChained)) break;
        entry = load<RuntimeFunction>(image.base + u.after);
        if (hops == 32 || !resolve(image, entry) || !read_unwind(image, entry.unwind, u)) return false;
        done = ~0u;                                  // all of the prologue of the first piece was run before another piece is reached
    }
    out.start = entry.begin;
    if (!epilogue && done >= u.prologue && (u.flags & (kTakesExceptions | kCleans))) {
        out.handler = load<uint32_t>(image.base + u.after);
        out.data = u.after + 4;
        out.takes = u.flags & kTakesExceptions;
        out.cleans = u.flags & kCleans;
    }
    if (!interrupted) {
        r.pc = load<uint64_t>(r.r[RSP]);
        r.r[RSP] += 8;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------- the host's calls
Call::Call(X64Context& context, Kind k) : c(context), outer(static_cast<Call*>(context.calls)), kind(k), stack(context.r[RSP]) { context.calls = this; }
Call::~Call() { unlink(); }
void Call::unlink() {
    if (linked_) c.calls = outer;
    linked_ = false;
}

namespace {

void restore(X64Context& c, const Registers& registers) {
    std::copy(std::begin(registers.r), std::end(registers.r), c.r);
    for (int i = 0; i < 16; ++i) { c.v[i].q[0] = registers.x[i][0]; c.v[i].q[1] = registers.x[i][1]; }
    c.df = 0;
}

// The host program's x64_call knows every address of the title; the table of nue::legacy_x64 need not (Xbox One has one of its own).
uint64_t enter_title(Call& call, uint64_t low, uint64_t target, const uint64_t* arguments, uint32_t count) {
    static constexpr unsigned kInRegisters[4] = {RCX, RDX, R8, R9};
    X64Context& c = call.c;
    const uint64_t frame = (low - 8 * uint64_t(std::max(count, 4u))) & ~uint64_t(15);       // the caller leaves room for the four in registers, too
    for (uint32_t i = 0; i < count; ++i) {
        if (i < 4) c.r[kInRegisters[i]] = arguments[i];
        else x64_store_plain<uint64_t>(frame + 8 * uint64_t(i), arguments[i]);
    }
    if (!c.fcw) c.fcw = kFcwWin64;
    call.slot = frame - 8;
    x64_store_plain<uint64_t>(call.slot, return_address());
    c.r[RSP] = call.slot;
    x64_call(c, target);
    return c.r[RAX];
}

// An exception that an outer catch block still has is not destroyed yet: `throw;` keeps the object.
bool held(const Call* from, uint64_t id) {
    for (; from; from = from->outer) if (from->caught && from->caught->id == id) return true;
    return false;
}

// Runs the destructors and __finally blocks of the functions before the one that takes it, as far as this call of the host has them.
void clean(X64Context& c, Flight& f) {
    while (f.walk.at() == Walk::At::Function && f.walk.depth() != f.depth) {
        if (f.walk.function().cleans) {
            CxxTables t;
            const Dialect dialect = read_tables(f.walk, t);
            if (dialect == Dialect::Scopes) leave_scopes(c, f, ~0u);
            else if (dialect == Dialect::Cxx && (f.what.cxx() || !t.cxx_only)) leave_states(c, f, t, -1);
        }
        f.walk.leave();
    }
}

// The function that takes it is the next one: cleans it up to the block, runs a catch block, and says where the title goes on. `c` is ready for that.
X64Resume finish(X64Context& c, std::unique_ptr<Flight> f) {
    clean(c, *f);
    const Registers& registers = f->registers;
    if (f->except) {
        leave_scopes(c, *f, f->scope);
        restore(c, registers);
        c.r[RAX] = f->what.code;                     // GetExceptionCode()
        return {f->target, registers.r[RSP]};
    }
    CxxTables t;
    read_tables(f->walk, t);
    leave_states(c, *f, t, f->inside.low);
    uint64_t place = 0;
    {
        Call block(c, Call::Kind::Block);
        block.back = &registers;
        block.progress = &f->inside;
        block.caught = &f->what;
        place = run_block(block, registers, f->low, f->image.base + f->clause.block, {0, f->frame});
    }
    if (!held(top(c), f->what.id)) destroy_object(c, registers, f->what, f->low);
    if (place < f->clause.places) place = f->clause.place[place];
    restore(c, registers);
    return {place, registers.r[RSP]};
}

[[noreturn]] void send_out(X64Context& c, std::unique_ptr<Flight> f) {
    const uint64_t frame = f->registers.r[RSP];
    top(c)->flight = std::move(f);
    throw X64Resume{0, frame};                       // 0: whoever has the frame asks x64_land
}

// When the function belongs to this call of the host, everything is done from here and only then the host's stack is left: what was thrown can be in it. Else
// the host functions between are left first, one call at a time, so that their own destructors run in their turn.
[[noreturn]] void go(X64Context& c, std::unique_ptr<Flight> f) {
    if (f->segment == top(c)) throw finish(c, std::move(f));
    send_out(c, std::move(f));
}

// The exception reached the end of a call. It is not caught here any more, so that exceptions of the blocks run next do not pile up on the host's stack.
[[noreturn]] void leave_call(Call& call, std::unique_ptr<Flight> f) {
    X64Context& c = call.c;
    if (!f) fatal("x64: the title left a function sideways, and there is no exception on its way");
    if (f->segment == &call)
        fatal("x64: the function at %s takes an exception and has no place where it can go on: it was generated without (resume_points)",
              place_name(f->registers.pc).c_str());
    clean(c, *f);
    if (call.caught && call.caught->id != f->what.id && !held(call.outer, call.caught->id)) destroy_object(c, *call.back, *call.caught, f->low);
    if (const char* why = f->walk.cross()) nobody(c, *f, why);
    const bool host = call.kind == Call::Kind::Host;
    call.unlink();
    if (host) send_out(c, std::move(f));
    go(c, std::move(f));
}

}  // namespace

uint64_t run_block(Call& call, const Registers& registers, uint64_t low, uint64_t target, std::initializer_list<uint64_t> arguments) {
    std::unique_ptr<Flight> f;
    try {
        restore(call.c, registers);
        return enter_title(call, low, target, arguments.begin(), uint32_t(arguments.size()));
    } catch (const X64Resume& r) {
        if (r.target) throw;                         // a longjmp: past this block
        f = std::move(call.flight);
    }
    leave_call(call, std::move(f));
}

// ---------------------------------------------------------------------------------------------------- walking
Walk::Walk(const X64Context& c) : call_(top(c)) {
    std::copy(std::begin(c.r), std::end(c.r), now_.r);
    for (int i = 0; i < 16; ++i) { now_.x[i][0] = c.v[i].q[0]; now_.x[i][1] = c.v[i].q[1]; }
    now_.pc = load<uint64_t>(now_.r[RSP]);
    now_.r[RSP] += 8;
    look();
}

void Walk::look() {
    function_ = {};
    if (now_.pc == return_address()) {
        if (!call_) return lost("nobody catches it, up to where the host called the title without x64_call_guest or x64_start_guest");
        if (call_->slot + 8 != now_.r[RSP]) return lost("the stack does not lead back to where the host called the title");
        at_ = At::Host;
        return;
    }
    const Span image = image_at(now_.pc);
    if (!image.base) return lost("nobody catches it, up to a return address that is in no registered image");
    if (!image.bytes) return lost("nobody catches it, up to an image that has no PE header in memory");
    const uint32_t place = uint32_t(now_.pc - image.base);
    // A call can be the last instruction of a function, when what it calls does not come back: the return address is then the start of the next one.
    RuntimeFunction entry, before;
    bool found = entry_at(image, place, entry);
    if (place && (!found || (entry.begin == place && start_of(image, entry) == place)) && entry_at(image, place - 1, before)) { entry = before; found = true; }
    caller_ = now_;
    if (!found) {                                    // a leaf: nothing on the stack but the return address
        function_ = {image, place, place, place, place, now_.r[RSP]};
        caller_.pc = load<uint64_t>(caller_.r[RSP]);
        caller_.r[RSP] += 8;
    } else if (!virtual_unwind(image, entry, caller_, function_)) return lost("the unwind data of a function is damaged");
    if (caller_.r[RSP] <= now_.r[RSP]) return lost("the unwind data of a function leads down the stack");
    at_ = At::Function;
}

void Walk::leave() {
    now_ = caller_;
    ++depth_;
    partly_ = false;
    look();
}

const char* Walk::cross() {
    const Call& call = *call_;
    switch (call.kind) {
    case Call::Kind::Destructor: return "it left a destructor that was running because of an exception";
    case Call::Kind::Copy: return "it left the copy constructor of an exception that was being caught";
    case Call::Kind::First: return "nobody catches it";
    case Call::Kind::Host:
        if (!call.outer) return "nobody catches it";
        now_.r[RSP] = call.stack + 8;                // the host leaves the registers that a function keeps as they were
        now_.pc = load<uint64_t>(call.stack);
        break;
    default: now_ = *call.back; break;
    }
    partly_ = call.progress != nullptr;
    if (partly_) progress_ = *call.progress;
    call_ = call.outer;
    look();
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------- throwing
void nobody(X64Context& c, const Flight& f, const char* why) {
    const std::string type = type_name(f.what), text = std::string(why) + "; thrown at " + place_name(f.what.address);
    x64_unhandled(c, f.what.code, type.c_str(), text.c_str());
}

void dispatch(X64Context& c, std::unique_ptr<Flight> f) {
    Walk w = f->walk;
    for (;; w.leave()) {
        while (w.at() == Walk::At::Host) if (const char* why = w.cross()) nobody(c, *f, why);
        if (w.at() == Walk::At::Lost) nobody(c, *f, w.why());
        if (!w.function().takes) continue;
        CxxTables t;
        const Dialect dialect = read_tables(w, t);
        if (dialect == Dialect::Scopes) {
            const Answer answer = scopes_take(c, *f, w);
            if (answer == Answer::GoOn) return;
            if (answer == Answer::Yes) break;
        } else if (dialect == Dialect::Cxx && (f->what.cxx() || !t.cxx_only)) {
            if (cxx_takes(*f, w, t)) break;
            if (t.no_except && !t.catch_block) nobody(c, *f, "it would leave a function declared noexcept");
        }
    }
    f->segment = w.call();
    f->depth = w.depth();
    f->registers = w.registers();
    f->entry = w.entry();
    f->image = w.function().image;

    // What was thrown can be a local variable of a host function that is left on the way. It moves then: nobody else has a pointer to it yet.
    const uint8_t here = 0;
    const uint64_t bottom = reinterpret_cast<uint64_t>(&here), end = reinterpret_cast<uint64_t>(f->segment);
    if (f->segment != top(c) && end > bottom && f->what.object - bottom < end - bottom) {
        const uint32_t bytes = std::max(object_bytes(f->what), 8u);
        std::shared_ptr<uint8_t[]> room(new uint8_t[bytes]);
        std::memcpy(room.get(), X64_MEM(f->what.object), bytes);
        f->what.object = f->what.words[1] = reinterpret_cast<uint64_t>(room.get());
        f->what.room = std::move(room);
    }
    if (!f->except) make_catch_object(c, *f);
    go(c, std::move(f));
}

}  // namespace nue::legacy::x64::msvc

// ---------------------------------------------------------------------------------------------------- the names of the contract
using namespace nue::legacy::x64;
using msvc::Call;
using msvc::Flight;

uint64_t x64_call_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count) {
    std::unique_ptr<Flight> f;
    Call call(c, Call::Kind::Host);
    try {
        const uint64_t result = msvc::enter_title(call, call.stack, target, arguments, count);
        c.r[RSP] = call.stack;
        return result;
    } catch (const X64Resume& r) {
        if (r.target) throw;
        f = std::move(call.flight);
    }
    msvc::leave_call(call, std::move(f));
}

uint64_t x64_start_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count) {
    Call call(c, Call::Kind::First);
    uint64_t place = 0;
    try {
        const uint64_t result = msvc::enter_title(call, call.stack, target, arguments, count);
        c.r[RSP] = call.stack;
        return result;
    } catch (const X64Resume& r) {
        place = r.target ? r.target : call.flight ? call.flight->registers.pc : 0;
    }
    fatal("x64: the title goes on at %s after an exception or a longjmp, and no function there can be entered in the middle (resume_points)",
          msvc::place_name(place).c_str());
}

uint64_t x64_land(X64Context& c, uint64_t entry_rsp) {
    Call* call = msvc::top(c);
    if (!call || !call->flight) fatal("x64: a function was asked to go on after an exception, and there is none on its way");
    if (call->flight->segment != call || call->flight->entry != entry_rsp)
        fatal("x64: the function at %s takes an exception and has no place where it can go on: it was generated without (resume_points)",
              msvc::place_name(call->flight->registers.pc).c_str());
    return msvc::finish(c, std::move(call->flight)).target;
}

void x64_register(const X64Module& module) {
    const uint32_t bytes = msvc::pe_bytes(*module.image);
    if (!bytes) fatal("x64: %s is not in memory with its PE header: its size and its unwind data are not known", module.name);
    register_module(module, bytes);
}
