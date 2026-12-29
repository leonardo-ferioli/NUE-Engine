// C++ exceptions over the tables of Microsoft's compiler (unwind_msvc.hpp): the FuncInfo of __CxxFrameHandler, 2 and 3, and what is the same for every
// version of the tables: what was thrown, which catch takes it, the object that the catch block gets, and the destructors.
//
// All addresses in the tables are relative to an image: a function's to its own, a ThrowInfo's to the one that throws, which can be another one or the layer's.
#include "unwind_msvc.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>
#include <mutex>

namespace nue::legacy::x64::msvc {
namespace {

struct OwnTypes { uint64_t base; uint32_t bytes; };
std::mutex g_types_mutex;
std::vector<OwnTypes>& own_types() { static auto* list = new std::vector<OwnTypes>; return *list; }
std::atomic<uint64_t> g_thrown{0};

constexpr uint32_t kCxxCode = 0xE06D7363, kRecordMagic = 0x19930520, kRecordMagicPure = 0x01994000;

// ---------------------------------------------------------------------------------------------------- what is thrown
struct ThrowInfo { uint32_t attributes, destructor, forward, catchable; };                                // catchable: a count, and that many of the next
struct Catchable { uint32_t properties, type; int32_t member, table, in_table; uint32_t bytes, copy; };    // from the most derived type to its bases
static_assert(sizeof(ThrowInfo) == 16 && sizeof(Catchable) == 28);

enum : uint32_t { kConst = 1, kVolatile = 2, kUnaligned = 4 };                                            // of a ThrowInfo and of a catch
enum : uint32_t { kPure = 8, kWindowsRuntime = 16 };                                                      // of a ThrowInfo
enum : uint32_t { kReference = 8, kOnlyCxx = 0x40, kTakesOldBadAlloc = 0x80 };                            // of a catch
enum : uint32_t { kSimple = 1, kOnlyByReference = 2, kVirtualBase = 4, kHandle = 8, kBadAlloc = 0x10 };   // of a Catchable

uint32_t catchable_count(const Thrown& e) {
    const uint32_t list = e.throw_info && e.image ? load<ThrowInfo>(e.throw_info).catchable : 0;
    return list ? load<uint32_t>(e.image + list) : 0;
}
uint64_t catchable_at(const Thrown& e, uint32_t i) { return e.image + load<uint32_t>(e.image + load<ThrowInfo>(e.throw_info).catchable + 4 + 4 * uint64_t(i)); }

const char* name_at(uint64_t descriptor) { return reinterpret_cast<const char*>(X64_MEM(descriptor + 16)); }           // behind two words

// From an object to its base: a plain offset, or one that the object's table of virtual bases has.
uint64_t to_base(uint64_t object, const Catchable& to) {
    uint64_t at = object + uint64_t(int64_t(to.member));
    if (to.table < 0) return at;
    const uint64_t table = load<uint64_t>(object + uint64_t(to.table));
    return at + uint64_t(to.table) + uint64_t(int64_t(load<int32_t>(table + uint64_t(int64_t(to.in_table)))));
}

bool fits(uint64_t image, const Clause& clause, const Thrown& e, const Catchable& as) {
    if ((clause.adjectives & kTakesOldBadAlloc) && (as.properties & kBadAlloc)) return true;
    const uint64_t wanted = image + clause.type, given = e.image + as.type;
    if (wanted != given && std::strcmp(name_at(wanted), name_at(given)) != 0) return false;
    if ((as.properties & kOnlyByReference) && !(clause.adjectives & kReference)) return false;
    return !(load<ThrowInfo>(e.throw_info).attributes & (kConst | kVolatile | kUnaligned) & ~clause.adjectives);       // a catch may be stricter, not laxer
}

// True: this catch takes it; `conversion` is the Catchable, 0 for catch (...).
bool clause_takes(uint64_t image, const Clause& clause, const Thrown& e, uint64_t& conversion) {
    conversion = 0;
    if (!clause.type || !*name_at(image + clause.type)) return e.cxx() || !(clause.adjectives & kOnlyCxx);
    if (!e.cxx()) return false;
    for (uint32_t i = 0, n = catchable_count(e); i < n; ++i) {
        const uint64_t at = catchable_at(e, i);
        if (fits(image, clause, e, load<Catchable>(at))) { conversion = at; return true; }
    }
    return false;
}

void damaged(const Function& f, const char* what) {
    const std::string name = place_name(f.image.base + f.start);
    nue_log_write(NUE_LOG_ERROR, "x64", nullptr, 0, "the exception tables of the function at %s are damaged (%s): it is passed over", name.c_str(), what);
}

}  // namespace

uint64_t base_of_types(uint64_t address) {
    {
        std::lock_guard lock(g_types_mutex);
        for (const OwnTypes& t : own_types()) if (address - t.base < t.bytes) return t.base;
    }
    return image_at(address).base;
}

const char* describe_cxx(X64Context& c, Thrown& e, uint64_t object, uint64_t throw_info) {
    e.code = kCxxCode;
    e.flags = 1;
    e.id = ++g_thrown;
    e.object = object;
    if (throw_info && object && (load<ThrowInfo>(throw_info).attributes & kWindowsRuntime)) {
        // The title throws a handle to an object of the Windows Runtime with one ThrowInfo for all of them. In front of the object is the address of what the
        // runtime knows about it: the real ThrowInfo is at 0x30, and at 0x40 a function that wants to be called before.
        const uint64_t handle = load<uint64_t>(object);
        if (!handle) return "a null handle was thrown";
        const uint64_t about = load<uint64_t>(handle - 8), prepare = about ? load<uint64_t>(about + 0x40) : 0, first = handle - 8;
        if (!about) return "it is an object of the Windows Runtime that does not say its type";
        throw_info = load<uint64_t>(about + 0x30);
        if (prepare) x64_call_guest(c, prepare, &first, 1);
    }
    e.image = throw_info ? base_of_types(throw_info) : 0;
    e.throw_info = throw_info;
    if (!e.image) { e.throw_info = 0; return "what is known about its type is in no registered image (x64_register, x64_host_types)"; }
    const uint64_t magic = load<ThrowInfo>(throw_info).attributes & kPure ? kRecordMagicPure : kRecordMagic;
    const uint64_t words[4] = {magic, e.object, e.throw_info, e.image};
    e.count = 4;
    std::copy(std::begin(words), std::end(words), e.words);
    return nullptr;
}

const char* describe_again(X64Context& c, Thrown& e) {
    const uint64_t address = e.address;
    for (const Call* call = top(c); call; call = call->outer) {
        if (!call->caught) continue;
        e = *call->caught;
        e.address = address;
        return nullptr;
    }
    e.code = kCxxCode;
    return "`throw;` with no exception being handled";
}

std::string type_name(const Thrown& e) {
    return e.cxx() && catchable_count(e) ? readable_type(name_at(e.image + load<Catchable>(catchable_at(e, 0)).type)) : std::string();
}
uint32_t object_bytes(const Thrown& e) { return e.cxx() && catchable_count(e) ? load<Catchable>(catchable_at(e, 0)).bytes : 0; }

// ---------------------------------------------------------------------------------------------------- catching
bool cxx_takes(Flight& f, const Walk& at, const CxxTables& t) {
    const uint64_t image = at.function().image.base;
    for (const Try& block : t.tries) {
        if (t.state < block.low || t.state > block.high) continue;
        for (const Clause& clause : block.clauses) {
            if (!clause_takes(image, clause, f.what, f.conversion)) continue;
            f.except = false;
            f.clause = clause;
            f.frame = t.frame;
            f.inside = {block.low, block.low, block.high, 0};
            return true;
        }
    }
    return false;
}

void make_catch_object(X64Context& c, Flight& f) {
    if (!f.conversion || !f.clause.object) return;           // catch (...), or a catch that gives it no name
    const Catchable as = load<Catchable>(f.conversion);
    const uint64_t to = f.frame + uint64_t(int64_t(f.clause.object)), object = f.what.object;
    if (f.clause.adjectives & kReference) return x64_store_plain<uint64_t>(to, to_base(object, as));
    if (as.properties & kSimple) {
        std::memmove(X64_MEM(to), X64_MEM(object), as.bytes);
        const uint64_t pointer = as.bytes == 8 ? load<uint64_t>(to) : 0;
        if (!pointer) return;
        x64_store_plain<uint64_t>(to, to_base(pointer, as));                                   // only pointers have anything but zeros there
        if (!(as.properties & kHandle)) return;
        const uint64_t handle = load<uint64_t>(to), add_reference = load<uint64_t>(load<uint64_t>(handle) + 8);
        Call call(c, Call::Kind::Copy);
        run_block(call, f.registers, f.low, add_reference, {handle});
    } else if (!as.copy) {
        std::memmove(X64_MEM(to), X64_MEM(to_base(object, as)), as.bytes);
    } else {
        Call call(c, Call::Kind::Copy);                      // the 1: the constructor makes the virtual bases, too
        run_block(call, f.registers, f.low, f.what.image + as.copy, {to, to_base(object, as), 1});
    }
}

void destroy_object(X64Context& c, const Registers& registers, const Thrown& e, uint64_t low) {
    if (!e.cxx() || !e.object || !e.throw_info) return;
    const ThrowInfo info = load<ThrowInfo>(e.throw_info);
    uint64_t object = e.object, destructor = info.destructor ? e.image + info.destructor : 0;
    if (!destructor && (info.attributes & kWindowsRuntime)) {
        object = load<uint64_t>(e.object);
        if (object) destructor = load<uint64_t>(load<uint64_t>(object) + 16);                  // Release
    }
    if (!destructor) return;
    Call call(c, Call::Kind::Destructor);
    run_block(call, registers, low, destructor, {object});
}

void leave_states(X64Context& c, Flight& f, const CxxTables& t, int32_t above) {
    const Registers& registers = f.walk.registers();
    const uint64_t image = f.walk.function().image.base;
    above = std::max(above, t.floor);
    size_t left = t.states.size();                           // a list that goes round would never end
    for (int32_t state = t.state; state > above && left; --left) {
        const State& s = t.states[size_t(state)];
        if (s.kind != State::Kind::Nothing) {
            Call call(c, Call::Kind::Destructor);
            const uint64_t place = t.frame + uint64_t(int64_t(s.object));
            if (s.kind == State::Kind::Block) run_block(call, registers, f.low, image + s.function, {0, t.frame});
            else run_block(call, registers, f.low, image + s.function, {s.kind == State::Kind::Object ? place : load<uint64_t>(place)});
        }
        state = s.next;
    }
}

// ---------------------------------------------------------------------------------------------------- the tables
Dialect read_tables(const Walk& at, CxxTables& out) {
    const Function& f = at.function();
    Cursor data(f.image, f.data);
    const uint32_t first = data.take<uint32_t>();
    if (!data.good || !first) return Dialect::None;
    if (first < kFirstSection) return sound_scopes(f) ? Dialect::Scopes : Dialect::None;       // too small for an address: how many there are in a list
    Cursor info(f.image, first);
    const uint32_t magic = info.take<uint32_t>();
    const bool version3 = info.good && (magic & 0x1FFFFFFF) - 0x19930520u <= 2;
    if (version3 ? !read_tables3(f, out) : !read_tables4(f, out)) {
        if (version3) damaged(f, "a FuncInfo");
        return Dialect::None;
    }
    // The inner ones first.
    std::stable_sort(out.tries.begin(), out.tries.end(), [](const Try& a, const Try& b) { return a.high - a.low < b.high - b.low; });
    if (const Progress* p = at.progress()) {
        out.state = p->state;
        std::erase_if(out.tries, [&](const Try& y) { return y.low > p->low || y.high <= p->high; });
    }
    return Dialect::Cxx;
}

// A function and its catch blocks have one FuncInfo together. The states of a catch block are those between the end of its try block and `last`, and in its
// frame is the address of the function's. Destructors that are run while the block is left end with its own states: the others are the function's, further
// out on the stack.
bool read_tables3(const Function& f, CxxTables& out) {
    out = {};
    Cursor c(f.image, load<uint32_t>(f.image.base + f.data));
    const uint32_t version = (c.take<uint32_t>() & 0x1FFFFFFF) - 0x19930520u;
    const uint32_t states = c.take<uint32_t>(), states_table = c.take<uint32_t>(), tries = c.take<uint32_t>(), tries_table = c.take<uint32_t>();
    const uint32_t places = c.take<uint32_t>(), places_table = c.take<uint32_t>();
    c.take<uint32_t>();                                      // where the frame has a state while blocks run: this code remembers it itself
    uint32_t flags = 0;
    if (version == 2) { c.take<uint32_t>(); flags = c.take<uint32_t>(); }                      // before the flags: throw() lists
    if (!c.good || version > 2 || states > f.image.bytes / 8 || tries > states || places > f.image.bytes / 8) return false;
    out.frame = f.establisher;
    out.cxx_only = flags & 1;
    out.no_except = flags & 4;

    out.states.resize(states);
    Cursor s(f.image, states_table);
    for (uint32_t i = 0; i < states; ++i) {
        out.states[i].next = s.take<int32_t>();
        out.states[i].function = s.take<uint32_t>();
        if (!s.good || out.states[i].next < -1 || out.states[i].next >= int32_t(states)) return false;
        if (out.states[i].function) out.states[i].kind = State::Kind::Block;
    }
    Cursor p(f.image, places_table);
    for (uint32_t i = 0; i < places; ++i) {                  // which state counts from which address on
        const uint32_t from = p.take<uint32_t>();
        const int32_t state = p.take<int32_t>();
        if (!p.good || state < -1 || state >= int32_t(states)) return false;
        if (from > f.place) break;
        out.state = state;
    }

    int32_t last = int32_t(states);
    Cursor t(f.image, tries_table);
    for (uint32_t i = 0; i < tries; ++i) {
        Try block;
        block.low = t.take<int32_t>();
        block.high = t.take<int32_t>();
        const int32_t end = t.take<int32_t>();
        const uint32_t count = t.take<uint32_t>();
        Cursor k(f.image, t.take<uint32_t>());
        if (!t.good || block.low < 0 || block.low > block.high || block.high >= end || end >= int32_t(states) || count > f.image.bytes / 20) return false;
        for (uint32_t n = 0; n < count; ++n) {
            Clause clause;
            clause.adjectives = k.take<uint32_t>();
            clause.type = k.take<uint32_t>();
            clause.object = k.take<int32_t>();
            clause.block = k.take<uint32_t>();
            const uint32_t frame = k.take<uint32_t>();
            if (!k.good) return false;
            if (clause.block == f.start && out.state > block.high && out.state <= end) {
                out.catch_block = true;
                out.floor = block.high;
                last = end;
                out.frame = load<uint64_t>(f.establisher + frame);
            }
            block.clauses.push_back(clause);
        }
        out.tries.push_back(std::move(block));
    }
    if (out.catch_block) std::erase_if(out.tries, [&](const Try& y) { return y.low <= out.floor || y.high > last; });
    return true;
}

}  // namespace nue::legacy::x64::msvc

// ---------------------------------------------------------------------------------------------------- the names of the contract
using namespace nue::legacy::x64;

void x64_host_types(uint64_t image, uint32_t size) {
    std::lock_guard lock(msvc::g_types_mutex);
    msvc::own_types().push_back({image, size});
}

void x64_cxx_throw(X64Context& c, uint64_t object, uint64_t throw_info) {
    auto f = std::make_unique<msvc::Flight>(c);
    f->what.address = f->walk.registers().pc;
    const char* why = object || throw_info ? msvc::describe_cxx(c, f->what, object, throw_info) : msvc::describe_again(c, f->what);
    if (why) msvc::nobody(c, *f, why);
    msvc::dispatch(c, std::move(f));
    fatal("x64: a C++ exception was thrown and the program went on behind it");
}

const X64Caught* x64_current_exception(X64Context& c) {
    for (const msvc::Call* call = msvc::top(c); call; call = call->outer) if (call->caught) return call->caught;
    return nullptr;
}
