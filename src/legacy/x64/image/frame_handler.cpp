// What the exception tables of a PE image name (pe.h): code that nothing but the exception machinery calls (catch blocks, filters, blocks of a __finally,
// destructors) and the places inside a function where it goes on after a `catch` or an `__except`.
//
// An UNWIND_INFO has the function's handler and, behind it, that handler's own data. Three dialects are known:
//   __C_specific_handler       a list of scopes, one for each __try: its extent, and the filter with the place of the __except block, or the __finally block
//   __CxxFrameHandler, 2, 3    FuncInfo: a list of states with the destructor each one runs, and the try blocks with their catch blocks. A catch block returns
//                              the address where the function goes on: no table has it, the code of the block does
//   __CxxFrameHandler4         the same in numbers of 1 to 5 bytes; the table has up to two of these addresses, and the code only what does not fit
// The name of the import that a handler jumps to says which one it is. One that is linked into the image has no name, and neither have the wrappers that look
// at the stack cookie first (__GSHandlerCheck_EH and its kin), which are always linked in: these are known by their data. A handler of another kind (one that
// only looks at the cookie, one of an assembler routine) names nothing that is missing here.
#include "pe.h"

#include "../analyse/program.h"                              // the decoder

#include <algorithm>
#include <bit>
#include <map>
#include <string_view>
#include <utility>

namespace nue::x64recomp {
namespace {

enum class Dialect : uint8_t { Unknown, Scopes, Cxx3, Cxx4 };
struct User { uint64_t function = 0, data = 0; };            // a function with a handler, and the RVA of the handler's data
struct Found {
    std::vector<uint64_t> functions, resume;
    uint64_t entries = 0;                                    // how much there was in the tables
};

struct FuncInfo3 { uint32_t magic; int32_t states; uint32_t states_table, tries, tries_table, places, places_table; };
struct State3 { int32_t next; uint32_t action; };
struct Try3 { int32_t low, high, last; uint32_t catches, catches_table; };
struct Catch3 { uint32_t adjectives, type; int32_t object; uint32_t block, frame; };
struct Scope { uint32_t begin, end, handler, target; };
static_assert(sizeof(FuncInfo3) == 28 && sizeof(State3) == 8 && sizeof(Try3) == 20 && sizeof(Catch3) == 20 && sizeof(Scope) == 16);

bool cxx3_magic(uint32_t magic) { return (magic & 0x1FFFFFFF) - 0x19930520u <= 2; }          // the top 3 bits are flags

// The head of a FuncInfo4 and of a catch in it say which fields follow.
enum : uint8_t { kIsSeparated = 0x02, kHasBlockFlags = 0x04, kHasStates = 0x08, kHasTries = 0x10, kReserved = 0x80 };
enum : uint8_t { kHasAdjectives = 0x01, kHasType = 0x02, kHasObject = 0x04, kPlacesAreRvas = 0x08, kCatchReserved = 0xC0 };

// Reads forward. After a read outside the image, and for a table that is in no section, `good` is false and every number is 0.
class Cursor {
public:
    Cursor(const Image& image, uint64_t rva) : good(image.section_of(rva) != nullptr), image_(image), at_(rva) {}
    bool good;
    template <class T> T take() {
        T v{};
        good = good && image_.read(at_, v);
        if (!good) return T{};
        at_ += sizeof(T);
        return v;
    }
    // 7 bits a byte in 1 to 4 bytes, or 32 bits in 5. The ones at the bottom of the first byte say how many bytes come after it.
    uint32_t number() {
        uint8_t first = 0;
        good = good && image_.read(at_, first);
        const int bytes = std::countr_one(static_cast<uint8_t>(first & 15)) + 1;
        uint64_t value = 0;
        for (int i = 0; i < bytes; ++i) value |= uint64_t(take<uint8_t>()) << (8 * i);
        return !good ? 0 : static_cast<uint32_t>(bytes == 5 ? value >> 8 : value >> bytes);
    }

private:
    const Image& image_;
    uint64_t at_;
};

class Reader {
public:
    Reader(Image& image, std::string& error) : image_(image), error_(error) {
        for (const UnwindFunction& u : image.unwind) if (u.fragment) pieces_.push_back({u.parent, u.extent});
        std::stable_sort(pieces_.begin(), pieces_.end(), [](const Piece& a, const Piece& b) { return a.function < b.function; });
    }

    bool run() {
        std::map<uint64_t, std::vector<User>> handlers;
        for (const UnwindFunction& u : image_.unwind) {
            UnwindInfo info;
            if (u.fragment || !read_unwind_info(image_, u.handler_data, info)) continue;
            if (!(info.flags & (UnwindInfo::kHandlesExceptions | UnwindInfo::kHandlesUnwinding))) continue;
            uint32_t handler = 0;
            if (!image_.read(info.after, handler)) return bad("the handler of a function is outside the image", u.extent.begin);
            if (!image_.executable(handler)) continue;       // hand-written assembler puts other things there: none of the dialects
            handlers[handler].push_back({u.extent.begin, info.after + 4});
        }
        Found found;
        // A function and its catch blocks share one FuncInfo, but not always the handler: the function's can be a wrapper that looks at the stack cookie.
        std::map<uint32_t, std::vector<uint64_t>> cxx3;
        for (const auto& [handler, users] : handlers) {
            const Dialect dialect = dialect_of(handler, users);
            for (const User& u : users) {
                uint32_t rva = 0;
                switch (dialect) {
                case Dialect::Unknown: break;
                case Dialect::Scopes: if (!read_scopes(u, found)) return false; break;
                case Dialect::Cxx4: if (!read_func_info4(u, found)) return false; break;
                case Dialect::Cxx3:
                    if (!image_.read(u.data, rva)) return bad("the exception tables of a function are outside the image", u.function);
                    cxx3[rva].push_back(u.function);
                    break;
                }
            }
        }
        for (const auto& [rva, functions] : cxx3) if (!read_func_info3(rva, functions, found)) return false;
        keep(found);
        return true;
    }

private:
    struct Piece { uint64_t function = 0; Extent extent; };

    bool bad(const char* what, uint64_t rva) { return damaged(error_, what, rva); }

    // ---- who has which code
    const UnwindFunction* entry_at(uint64_t rva) const {
        auto it = std::upper_bound(image_.unwind.begin(), image_.unwind.end(), rva, [](uint64_t a, const UnwindFunction& u) { return a < u.extent.begin; });
        if (it == image_.unwind.begin()) return nullptr;
        --it;
        return rva < it->extent.end ? &*it : nullptr;
    }
    // The start of the function that has the code at `rva`, in one of its pieces or not; kNone where .pdata has nothing.
    uint64_t owner_of(uint64_t rva) const { const UnwindFunction* u = entry_at(rva); return !u ? kNone : u->fragment ? u->parent : u->extent.begin; }

    bool add_function(uint64_t rva, Found& found) {
        const UnwindFunction* u = entry_at(rva);
        if (!image_.executable(rva)) return bad("an exception table names a function where there is no code", rva);
        if (u && (u->fragment || u->extent.begin != rva)) return bad("an exception table names a function in the middle of another", rva);
        found.functions.push_back(rva);
        return true;
    }
    bool add_catch(uint64_t rva, Found& found) {             // it has a frame, so .pdata has it
        const UnwindFunction* u = entry_at(rva);
        return u && !u->fragment && u->extent.begin == rva ? add_function(rva, found) : bad("a catch block that .pdata does not have", rva);
    }

    // Where the function goes on after a catch block that returns the address: `lea rax, [rip + x]` in the block, one for each place it can leave to. In any
    // register, the address of code inside one of the `owners` (the function, and its other catch blocks for a try inside one) can be nothing else.
    void find_continuations(uint64_t block, const std::vector<uint64_t>& owners, Found& found) const {
        const auto sweep = [&](const Extent& part) {
            for (uint64_t at = part.begin; at < part.end;) {
                Decoded d;
                if (!decode(image_, at, d)) { ++at; continue; }
                at = d.next();
                const uint64_t target = d.is(ZYDIS_MNEMONIC_LEA) ? target_of(d, 1) : kNone;
                const uint64_t owner = target == kNone ? kNone : owner_of(target);
                if (owner == kNone || owner == block || owner == target) continue;
                if (std::binary_search(owners.begin(), owners.end(), owner)) found.resume.push_back(target);
            }
        };
        if (const UnwindFunction* u = entry_at(block)) sweep(u->extent);
        auto it = std::lower_bound(pieces_.begin(), pieces_.end(), block, [](const Piece& a, uint64_t b) { return a.function < b; });
        for (; it != pieces_.end() && it->function == block; ++it) sweep(it->extent);
    }

    // ---- which handler it is
    // The import behind `jmp [rip + slot]`, also behind the `jmp` that an incremental link puts in front.
    const Import* import_behind(uint64_t handler) const {
        for (int jumps = 0; jumps < 4; ++jumps) {
            Decoded d;
            if (!decode(image_, handler, d) || !d.is(ZYDIS_MNEMONIC_JMP)) return nullptr;
            const uint64_t target = target_of(d, 0);
            if (target == kNone) return nullptr;
            if (d.operands[0].type == ZYDIS_OPERAND_TYPE_MEMORY) return image_.import_at(target);
            handler = target;
        }
        return nullptr;
    }
    static Dialect dialect_named(std::string_view name) {
        if (name == "__C_specific_handler" || name == "__C_specific_handler_noexcept") return Dialect::Scopes;
        if (name == "__CxxFrameHandler" || name == "__CxxFrameHandler2" || name == "__CxxFrameHandler3") return Dialect::Cxx3;
        return name == "__CxxFrameHandler4" ? Dialect::Cxx4 : Dialect::Unknown;
    }
    // Without a name: the dialect that more than half of the handler's functions make sense in. Data of something else hardly ever passes the checks, and never
    // for most functions; a function whose data fails where the others' is sound is damaged, and the reading that follows says so. Empty tables, which are
    // sound and say nothing, have no vote.
    Dialect dialect_of(uint64_t handler, const std::vector<User>& users) {
        if (const Import* known = import_behind(handler)) return dialect_named(known->name);
        size_t scopes[2] = {}, cxx4[2] = {};                 // those where it fails, those where it makes sense
        const auto vote = [](size_t (&votes)[2], bool sound, const Found& found) { if (!sound || found.entries) ++votes[sound]; };
        for (const User& u : users) {
            uint32_t rva = 0, magic = 0;
            if (image_.read(u.data, rva) && image_.read(rva, magic) && cxx3_magic(magic)) return Dialect::Cxx3;
            Found one, other;
            const bool as_scopes = read_scopes(u, one), as_cxx4 = read_func_info4(u, other);
            vote(scopes, as_scopes, one);
            vote(cxx4, as_cxx4, other);
        }
        error_.clear();
        return scopes[1] > scopes[0] ? Dialect::Scopes : cxx4[1] > cxx4[0] ? Dialect::Cxx4 : Dialect::Unknown;
    }

    // ---- __C_specific_handler
    bool read_scopes(const User& u, Found& found) {
        uint32_t count = 0;
        if (!image_.read(u.data, count) || !image_.inside(u.data + 4, uint64_t(count) * sizeof(Scope)))
            return bad("the list of a function's __try blocks runs out of the image", u.function);
        found.entries += count;
        for (uint32_t i = 0; i < count; ++i) {
            Scope s;
            if (!image_.read(u.data + 4 + uint64_t(i) * sizeof(Scope), s) || s.begin > s.end || owner_of(s.begin) != u.function)
                return bad("a __try block is outside its function", u.function);
            if (s.target) {                                  // __except; without one it is a __finally, and the handler its block
                if (owner_of(s.target) != u.function) return bad("an __except block is outside its function", u.function);
                found.resume.push_back(s.target);
                if (s.handler == 1) continue;                // no filter: it takes everything
            }
            if (!add_function(s.handler, found)) return false;
        }
        return true;
    }

    // ---- __CxxFrameHandler3
    bool read_func_info3(uint32_t rva, std::vector<uint64_t> owners, Found& found) {
        FuncInfo3 t;
        if (!image_.read(rva, t) || !cxx3_magic(t.magic)) return bad("the exception tables of a function are not a FuncInfo of a known version", rva);
        if (t.states < 0 || !image_.inside(t.states_table, uint64_t(uint32_t(t.states)) * sizeof(State3))
            || !image_.inside(t.tries_table, uint64_t(t.tries) * sizeof(Try3))) return bad("a FuncInfo is damaged", rva);
        for (uint32_t i = 0; i < uint32_t(t.states); ++i) {
            State3 s;
            if (!image_.read(t.states_table + uint64_t(i) * sizeof(State3), s) || s.next < -1 || s.next >= t.states)
                return bad("the states of a FuncInfo are damaged", rva);
            if (s.action && !add_function(s.action, found)) return false;
        }
        std::vector<uint64_t> blocks;
        for (uint32_t i = 0; i < t.tries; ++i) {
            Try3 y;
            if (!image_.read(t.tries_table + uint64_t(i) * sizeof(Try3), y) || y.low < 0 || y.low > y.high || y.high >= y.last || y.last >= t.states
                || !image_.inside(y.catches_table, uint64_t(y.catches) * sizeof(Catch3))) return bad("the try blocks of a FuncInfo are damaged", rva);
            for (uint32_t k = 0; k < y.catches; ++k) {
                Catch3 c;
                if (!image_.read(y.catches_table + uint64_t(k) * sizeof(Catch3), c)) return bad("the try blocks of a FuncInfo are damaged", rva);
                if (!add_catch(c.block, found)) return false;
                blocks.push_back(c.block);
            }
        }
        owners.insert(owners.end(), blocks.begin(), blocks.end());
        std::sort(owners.begin(), owners.end());
        for (const uint64_t block : blocks) find_continuations(block, owners, found);
        return true;
    }

    // ---- __CxxFrameHandler4. Numbers that nobody needs here are checked all the same: this is also how the dialect is recognised.
    bool read_func_info4(const User& u, Found& found) {
        uint32_t rva = 0;
        if (!image_.read(u.data, rva)) return bad("the exception tables of a function are outside the image", u.function);
        Cursor c(image_, rva);
        const uint8_t head = c.take<uint8_t>();
        if (head & kReserved) return bad("the exception tables of a function are not a FuncInfo4 of a known form", rva);
        if (head & kHasBlockFlags) c.number();
        const uint32_t states_table = head & kHasStates ? c.take<uint32_t>() : 0;
        const uint32_t tries_table = head & kHasTries ? c.take<uint32_t>() : 0;
        const uint32_t places_table = c.take<uint32_t>();
        if (!c.good) return bad("a FuncInfo4 runs out of the image", rva);
        uint32_t states = 0;
        if (head & kHasStates && !read_states4(states_table, states, found)) return false;
        if (!read_places4(u.function, places_table, (head & kIsSeparated) != 0, states, found)) return false;
        return !(head & kHasTries) || read_tries4(u.function, tries_table, states, found);
    }
    bool read_states4(uint32_t rva, uint32_t& states, Found& found) {
        Cursor c(image_, rva);
        states = c.number();
        found.entries += states;
        for (uint32_t i = 0; i < states && c.good; ++i) {
            const uint32_t kind = c.number() & 3;            // above it: how far back the state is that comes next
            if (kind == 0) continue;                         // nothing to run
            const uint32_t action = c.take<uint32_t>();      // 1: the destructor of an object in the frame, 2: of one that the frame points to, 3: a block
            if (kind != 3) c.number();                       // where in the frame
            if (c.good && !add_function(action, found)) return false;
        }
        return c.good || bad("the states of a FuncInfo4 run out of the image", rva);
    }
    // From which instruction on which state counts, for every piece of the function by itself when it has several. Both lists can be empty.
    bool read_places4(uint64_t function, uint32_t rva, bool separated, uint32_t states, Found& found) {
        std::vector<std::pair<uint64_t, uint64_t>> maps;     // the start of a piece, its map
        if (separated) {
            Cursor c(image_, rva);
            for (uint32_t n = c.number(); n && c.good; --n) {
                const uint32_t begin = c.take<uint32_t>(), map = c.take<uint32_t>();
                if (c.good) maps.push_back({begin, map});
            }
            if (!c.good) return bad("the pieces of a function are damaged in its FuncInfo4", rva);
        } else maps.push_back({function, rva});
        for (const auto& [begin, map] : maps) {
            const UnwindFunction* piece = entry_at(begin);
            if (!piece || piece->extent.begin != begin || owner_of(begin) != function) return bad("a FuncInfo4 is about a piece of another function", function);
            Cursor c(image_, map);
            uint64_t at = begin;
            bool sound = true;
            for (uint32_t n = c.number(); n && c.good && sound; --n, ++found.entries) {
                at += c.number();
                sound = c.number() <= std::max(states, 1u) && at <= piece->extent.end;       // one more than the state: the first is -1
            }
            if (!c.good || !sound) return bad("the map from code to states of a FuncInfo4 is damaged", map);
        }
        return true;
    }
    bool read_tries4(uint64_t function, uint32_t rva, uint32_t states, Found& found) {
        Cursor c(image_, rva);
        for (uint32_t n = c.number(); n && c.good; --n) {
            const uint32_t low = c.number(), high = c.number(), last = c.number(), catches = c.take<uint32_t>();
            if (!c.good || low > high || high >= last || last >= states) return bad("the try blocks of a FuncInfo4 are damaged", rva);
            Cursor h(image_, catches);
            for (uint32_t k = h.number(); k && h.good; --k) {
                const uint8_t head = h.take<uint8_t>();
                const unsigned places = head >> 4 & 3;
                if (head & kCatchReserved || places == 3) return bad("a catch block of a form that is not known in a FuncInfo4", catches);
                if (head & kHasAdjectives) h.number();
                if (head & kHasType) h.take<uint32_t>();
                if (head & kHasObject) h.number();
                const uint32_t block = h.take<uint32_t>();
                if (!h.good) break;
                if (!add_catch(block, found)) return false;
                for (unsigned p = 0; p < places; ++p) {
                    const uint64_t at = head & kPlacesAreRvas ? uint64_t(h.take<uint32_t>()) : function + h.number();
                    if (!h.good) break;
                    if (owner_of(at) != function) return bad("a function goes on after a catch block in another function", block);
                    found.resume.push_back(at);
                }
                if (!places) find_continuations(block, {function}, found);
            }
            if (!h.good) return bad("the catch blocks of a FuncInfo4 run out of the image", catches);
        }
        return c.good || bad("the try blocks of a FuncInfo4 run out of the image", rva);
    }

    // What .pdata does not have of these functions are leaves with a line or two of code, and nothing else in the image leads to them. Their extent is not
    // known, so they go where the analysis takes starts without one from.
    void keep(Found& found) {
        const auto tidy = [](std::vector<uint64_t>& list) {
            std::sort(list.begin(), list.end());
            list.erase(std::unique(list.begin(), list.end()), list.end());
        };
        tidy(found.functions);
        tidy(found.resume);
        for (const uint64_t rva : found.functions) if (!entry_at(rva)) image_.initializers.push_back(rva);
        for (const uint64_t rva : found.resume) image_.resume_points.push_back({rva, ResumePoint::CatchContinuation});
    }

    Image& image_;
    std::string& error_;
    std::vector<Piece> pieces_;                              // sorted by function
};

}  // namespace

bool read_frame_handlers(Image& image, std::string& error) { return Reader(image, error).run(); }

}  // namespace nue::x64recomp
