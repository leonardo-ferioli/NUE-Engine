// Microsoft's exceptions over code recompiled from x86-64: what the files of this subject share. The names the host program uses are at the end of
// nue_legacy/x64/runtime.hpp; how an exception goes from the function that throws it to the one that catches it is in notes/msvc_exceptions.md.
//
//   unwind_msvc.cpp       the unwinder (what RtlVirtualUnwind does), the list of the host's calls, the search, leaving functions, running catch blocks
//   frame_handler3.cpp    the tables of __CxxFrameHandler, 2 and 3 as CxxTables, and what both versions do with them: types, objects, destructors
//   frame_handler4.cpp    the compressed tables of __CxxFrameHandler4 as CxxTables
//   seh.cpp               the lists of __C_specific_handler: filters, __except, __finally; RaiseException
//   windows_names.cpp     the decorated name of a type, readable
#pragma once
#include "nue_legacy/x64/runtime.hpp"

#include <bit>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::x64::msvc {

template <class T> inline T load(uint64_t address) { return x64_load_plain<T>(address); }

// ---------------------------------------------------------------------------------------------------- images
inline constexpr uint32_t kFirstSection = 0x1000;    // below it are the headers of an image: no table is there

struct Span {                                        // an image in memory
    uint64_t base = 0;
    uint32_t bytes = 0;
    bool has(uint64_t rva, uint64_t size = 1) const { return rva <= bytes && size <= bytes - rva; }
};
Span image_at(uint64_t address);                     // of a registered module; base 0: none; bytes 0: one that is not a PE image
uint64_t base_of_types(uint64_t address);            // what the addresses in a ThrowInfo at `address` are relative to; 0: unknown
std::string place_name(uint64_t address);            // "title.exe+1234"

struct RuntimeFunction { uint32_t begin = 0, end = 0, unwind = 0; };           // an entry of .pdata
bool entry_at(const Span& image, uint64_t rva, RuntimeFunction& out);
uint32_t start_of(const Span& image, RuntimeFunction entry);                   // of the function an entry is a piece of; 0: damaged

// Reads the tables of an image forward. After a read outside of it `good` is false and every number is 0.
class Cursor {
public:
    Cursor(const Span& image, uint64_t rva) : good(rva >= kFirstSection), image_(image), at_(rva) {}
    bool good;
    uint64_t at() const { return at_; }
    template <class T> T take() {
        good = good && image_.has(at_, sizeof(T));
        if (!good) return T{};
        const T value = load<T>(image_.base + at_);
        at_ += sizeof(T);
        return value;
    }
    // The compressed tables: 7 bits a byte in 1 to 4 bytes, or 32 bits in 5. The ones at the bottom of the first byte say how many bytes come after it.
    uint32_t number() {
        const uint8_t first = take<uint8_t>();
        const int more = std::countr_one(static_cast<uint8_t>(first & 15));
        uint64_t value = first;
        for (int i = 1; i <= more; ++i) value |= uint64_t(take<uint8_t>()) << (8 * i);
        return !good ? 0 : static_cast<uint32_t>(more == 4 ? value >> 8 : value >> (more + 1));
    }

private:
    Span image_;
    uint64_t at_;
};

// ---------------------------------------------------------------------------------------------------- frames
struct Registers {
    uint64_t r[16] = {};
    uint64_t x[16][2] = {};                          // xmm
    uint64_t pc = 0;                                 // where the function goes on when what it called returns
};

struct Function {                                    // the one that has a place in the code
    Span image;
    uint32_t begin = 0, end = 0;                     // its piece with the place
    uint32_t start = 0;                              // its first piece: the one that is not chained to another
    uint32_t place = 0;
    uint64_t establisher = 0;                        // the address everything in its frame is relative to
    uint32_t handler = 0, data = 0;                  // the language handler and its tables
    bool takes = false, cleans = false;              // it wants to be asked about exceptions, told about unwinding. False in a prologue and in an epilogue
};

// What RtlVirtualUnwind does: `r`, the registers at a place in the function of `entry`, become those its caller gets back. False: the unwind data is damaged.
bool virtual_unwind(const Span& image, RuntimeFunction entry, Registers& r, Function& out);

// How far a function was left already, when one of its own blocks was running: its catch block, or a __finally.
struct Progress {
    int32_t state = -1;                              // C++: the state it is in now
    int32_t low = 0, high = -1;                      // and the try block whose catch block it was: only the ones around it can take what comes next
    uint32_t scope = 0;                              // __try: the first of the list that is still to be looked at
};

struct Flight;
struct Thrown : X64Caught {                          // image: what the addresses in throw_info are relative to
    Thrown() : X64Caught{} {}
    uint32_t flags = 0;                              // 1: the program cannot go on where it was thrown
    uint64_t id = 0;                                 // the same when a catch block throws it again
    uint64_t address = 0;                            // of the throw
    uint32_t count = 0;
    uint64_t words[15] = {};                         // RaiseException's arguments; of a C++ exception, what Windows has there
    std::shared_ptr<uint8_t[]> room;                 // where the object is, when it could not stay where it was
    bool cxx() const { return code == 0xE06D7363; }
};

// A call of the host into the title that is running. They live on the host's stack and are a list in the context (X64Context::calls): a fiber has a context
// of its own. The walk over a guest stack ends at each one, and the kind says where it goes on.
struct Call {
    enum class Kind : uint8_t {
        First,                                       // of a thread or a fiber: nothing of the title is behind it
        Host,                                        // a host function that the title had called
        Filter, Block, Finally,                      // run by this code: the filter of an __except, a catch block, a __finally
        Destructor, Copy                             // run by this code, and no exception may leave them
    };
    Call(X64Context& context, Kind k);
    ~Call();
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;
    void unlink();                                   // it ended

    X64Context& c;
    Call* const outer;
    const Kind kind;
    uint64_t stack;                                  // the stack pointer when it began; Host: the title's return address is there
    uint64_t slot = 0;                               // where its own return address is
    const Registers* back = nullptr;                 // Filter, Block, Finally: the function an exception goes on to when it leaves the block
    const Progress* progress = nullptr;
    const Thrown* caught = nullptr;                  // Block: the exception
    std::unique_ptr<Flight> flight;                  // an exception on its way to a function in this call, or out of it

private:
    bool linked_ = true;
};
inline Call* top(const X64Context& c) { return static_cast<Call*>(c.calls); }

// From a throw outwards, one function at a time, across the host's calls.
class Walk {
public:
    enum class At : uint8_t { Function, Host, Lost };
    explicit Walk(const X64Context& c);              // `c` as a host function received it
    At at() const { return at_; }
    const char* why() const { return why_; }         // Lost: the reason
    const Function& function() const { return function_; }
    const Registers& registers() const { return now_; }
    uint64_t entry() const { return caller_.r[RSP] - 8; }      // the function's stack pointer when it was called
    const Progress* progress() const { return partly_ ? &progress_ : nullptr; }
    const Call* call() const { return call_; }       // the call of the host that this part of the stack belongs to
    uint32_t depth() const { return depth_; }        // functions left behind
    void leave();
    const char* cross();                             // Host: to what is behind the call. Not null: nothing is, and why

private:
    void look();
    void lost(const char* why) { at_ = At::Lost; why_ = why; }
    At at_ = At::Lost;
    bool partly_ = false;
    uint32_t depth_ = 0;
    const char* why_ = "";
    const Call* call_ = nullptr;
    Progress progress_;
    Function function_;
    Registers now_, caller_;
};

// ---------------------------------------------------------------------------------------------------- C++ tables
struct State {                                       // what leaving a state runs
    enum class Kind : uint8_t { Nothing, Block, Object, Pointer } kind = Kind::Nothing;      // a block of the function, or a destructor and where its object is
    int32_t next = -1;
    uint32_t function = 0;
    int32_t object = 0;
};
struct Clause {                                      // a catch
    uint32_t adjectives = 0, type = 0;               // type 0: catch (...)
    int32_t object = 0;                              // where in the frame it wants the object; 0: nowhere
    uint32_t block = 0;
    uint32_t places = 0;                             // version 4: the block returns which one of these the function goes on at
    uint64_t place[2] = {};
};
struct Try { int32_t low = 0, high = 0; std::vector<Clause> clauses; };        // the states it covers
struct CxxTables {
    uint64_t frame = 0;                              // what the blocks get: the frame of the function, also when it is one of its catch blocks that was running
    int32_t state = -1;                              // at the function's place
    int32_t floor = -1;                              // a catch block of version 3 has the states above this one; the others are its function's
    bool catch_block = false, cxx_only = false, no_except = false;
    std::vector<State> states;
    std::vector<Try> tries;                          // those that can take an exception here
};
enum class Dialect : uint8_t { None, Cxx, Scopes };
Dialect read_tables(const Walk& at, CxxTables& out);                           // by what the data is: a handler that is linked into the title has no name
bool read_tables3(const Function& f, CxxTables& out);                          // f.data: the address of the FuncInfo. False: it is not one, or it is damaged
bool read_tables4(const Function& f, CxxTables& out);
bool sound_scopes(const Function& f);

// ---------------------------------------------------------------------------------------------------- an exception on its way
struct Seh;                                          // what filters are shown (seh.cpp)
struct Flight {
    explicit Flight(const X64Context& c) : low(c.r[RSP]), walk(c) {}
    Thrown what;
    uint64_t low;                                    // the guest's stack is in use from here up, until the exception is caught and done with
    Walk walk;                                       // the next function to leave
    std::shared_ptr<Seh> seh;

    // Who takes it, once the search has found it.
    bool except = false;                             // an __except block; else a catch block
    const Call* segment = nullptr;
    uint32_t depth = 0;                              // Walk::depth of the function
    Registers registers;                             // the function's
    uint64_t entry = 0;
    Span image;
    Clause clause;
    uint64_t conversion = 0;                         // the CatchableType that fits; 0: catch (...)
    uint64_t frame = 0;
    Progress inside;                                 // what is left of the function while its catch block runs
    uint32_t scope = 0;
    uint64_t target = 0;                             // the __except block
};

// Throws: finds who takes it and goes there. Returns only when a filter says that the program goes on where it was, with `c` as it was.
void dispatch(X64Context& c, std::unique_ptr<Flight> f);
// What was thrown, into `e`. Not null: it cannot be, and why.
const char* describe_cxx(X64Context& c, Thrown& e, uint64_t object, uint64_t throw_info);
const char* describe_again(X64Context& c, Thrown& e);                          // `throw;`: the exception of the innermost catch block that is running
[[noreturn]] void nobody(X64Context& c, const Flight& f, const char* why);

// Runs a block or a destructor of the title below `low`, with the registers that the function it belongs to had. Returns rax. When an exception leaves it,
// that one goes on from there, and this does not return.
uint64_t run_block(Call& call, const Registers& registers, uint64_t low, uint64_t target, std::initializer_list<uint64_t> arguments);

bool cxx_takes(Flight& f, const Walk& at, const CxxTables& t);                 // a catch of this function; fills `f`
void make_catch_object(X64Context& c, Flight& f);
void leave_states(X64Context& c, Flight& f, const CxxTables& t, int32_t above);
void destroy_object(X64Context& c, const Registers& registers, const Thrown& e, uint64_t low);
uint32_t object_bytes(const Thrown& e);
std::string type_name(const Thrown& e);              // "" for one that is not C++

enum class Answer : uint8_t { No, Yes, GoOn };       // GoOn: a filter wants the program to go on where it was
Answer scopes_take(X64Context& c, Flight& f, const Walk& at);
void leave_scopes(X64Context& c, Flight& f, uint32_t before);                  // the __finally blocks of the function, up to that place in the list

std::string readable_type(const char* decorated);    // ".?AVlength_error@std@@" -> "std::length_error"; what is not understood stays as it is

}  // namespace nue::legacy::x64::msvc
