// What the scenes have to return, and in which order their blocks have to run.
#include "run.hpp"

namespace exceptions_test {
namespace {
using Log = std::vector<uint32_t>;
constexpr uint32_t kRounds = 100000;
}  // namespace

// The filter accepts, says to go on, or declines; the block runs with the locals of its own activation and returns through the parent's caller.
void run_except(Bed& g) {
    CHECK_EQ(g.run("except", {5, kTaken}), 105u);
    CHECK_EQ(g.run("except", {0xFFFFFFFF, kTaken}), 99u);
    CHECK_EQ(g.run("except", {5, kGoOn}), 7u);
    CHECK_EQ(g.kernel.raised, 3);
    uint32_t code = 0;
    try { g.run("except", {5, 0xE0000009}); } catch (const Unhandled& e) { code = e.code; }
    CHECK_EQ(code, 0xE0000009u);
    g.recover();
    CHECK_EQ(g.run("except", {6, kTaken}), 106u);
}

// First the filter is asked, then the __finally blocks run from the inside out, then the block. Without an exception the function calls them itself.
void run_finally(Bed& g) {
    CHECK_EQ(g.run("order", {kAny}), kAny);
    CHECK(g.log() == (Log{5, 3, 2, 1, 9}));
    CHECK_EQ(g.run("order", {0}), 0u);
    CHECK(g.log() == (Log{3, 2, 1}));
}

void run_retry(Bed& g) {
    CHECK_EQ(g.run("retry", {1}), 1u);
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("retry", {kRounds}), kRounds);
    CHECK(g.kernel.stack_stays());
}

// The same place in several activations of one function: the one whose filter accepted goes on.
void run_recursive(Bed& g) {
    CHECK_EQ(g.run("recursive", {0, 0}), 10u);
    CHECK(g.log() == (Log{0}));
    CHECK_EQ(g.run("recursive", {2, 0}), 2010u);
    CHECK(g.log() == (Log{0}));
    CHECK_EQ(g.run("recursive", {2, 1}), 1011u);
    CHECK(g.log() == (Log{0, 1}));
    CHECK_EQ(g.run("recursive", {2, 2}), 12u);
    CHECK(g.log() == (Log{0, 1, 2}));
    CHECK_EQ(g.run("recursive", {5, 3}), 2013u);
    g.log();
}

// The __finally block goes on after its own __try, comes back to who unwinds, and only then the outer block runs.
void run_inside(Bed& g) {
    for (int n = 0; n < 3; ++n) {
        CHECK_EQ(g.run("inside", {}), 0x42u);
        CHECK(g.log() == (Log{6, 2, 3, 9}));
    }
}

void run_divide(Bed& g) {
    CHECK_EQ(g.run("divide", {100, uint32_t(-7)}), uint32_t(-14));
    CHECK_EQ(g.get(g.at("fault")), 0u);
    CHECK_EQ(g.run("divide", {100, 0}), kNone);
    CHECK_EQ(g.get(g.at("fault")), 0xC0000094u);
    CHECK_EQ(g.get(g.at("fault") + 4), g.at("divide.at"));
    CHECK_EQ(g.run("divide", {9, 3}), 3u);
}

// A function of the host stands between the throw and its target. What it holds is let go.
void run_abandon(Bed& g) {
    CHECK_EQ(g.run("abandon", {g.at("answers")}), 0x21u);
    CHECK_EQ(g.run("abandon", {g.at("raises")}), 0x77u);
    CHECK_EQ(g.kernel.taken, 2);
    CHECK_EQ(g.kernel.held, 0);
}

void run_catch(Bed& g) {
    CHECK_EQ(g.run("catches", {0}), 1000u);
    CHECK(g.log() == (Log{1}));
    CHECK_EQ(g.run("catches", {7}), 1021u);                                     // 7 + the 14 it caught
    CHECK(g.log() == (Log{1}));                                                 // what was made inside the try is destroyed once
    CHECK_EQ(g.run("outside", {g.at("again"), 10}), 5021u);                     // 10, 11 from the first continuation, and their sum out of the second
    CHECK_EQ(g.run("outside", {g.at("rethrows"), 7}), 5107u);
    CHECK(g.log() == (Log{1}));
    CHECK_EQ(g.run("outside", {g.at("rethrows"), 0}), 0xBADu);
    CHECK_EQ(g.run("outside", {g.at("throws_thing"), 3}), 5003u);
    uint32_t code = 0;
    try { g.run("throws", {3}); } catch (const Unhandled& e) { code = e.code; }
    CHECK_EQ(code, 0xE06D7363u);
    g.recover();
    // Functions that only the table of a throw names.
    CHECK_EQ(call_guest(g.ctx, g.at("thing.destroy"), {}), 0xD0u);
    CHECK_EQ(call_guest(g.ctx, g.at("thing.copy"), {}), 0xC0u);
}

// The catch block goes on inside itself, on its own stack, and returns to who called it.
void run_nested(Bed& g) {
    CHECK_EQ(g.run("nested", {1}), 5u + 3 + 0x1234);
    CHECK_EQ(g.run("nested", {3}), 15u + 3 + 0x1234);
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("nested", {5000}), 25000u + 3 + 0x1234);
    CHECK(g.kernel.stack_stays());
}

void run_rounds(Bed& g) {
    CHECK_EQ(g.run("rounds", {1}), 1u);
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("rounds", {kRounds}), kRounds);
    CHECK(g.kernel.stack_stays());
}

void run_longjmp(Bed& g) {
    CHECK_EQ(g.run("jump_back", {5}), 0x0B10u);
    CHECK(g.log() == (Log{7}));                                                 // the __finally block of the function that was left
    CHECK_EQ(g.run("jump_back", {0}), 0x0B0Cu);                                 // setjmp never returns 0 the second time
    CHECK(g.log() == (Log{7}));
    // The same return address in three activations.
    CHECK_EQ(g.run("jump_far", {2, 0}), 2077u);
    CHECK_EQ(g.run("jump_far", {2, 1}), 1333u);
    CHECK_EQ(g.run("jump_far", {2, 2}), 589u);
    CHECK_EQ(g.run("jump_far", {0, 0}), 77u);
    // Into a function that has returned: the guest stops with the place it asked for.
    CHECK_EQ(g.run("saves", {}), 0u);
    uint32_t address = 0;
    std::string why;
    try { g.run("leap", {g.at("buffers"), 1}); } catch (const GuestFault& e) { address = e.address; why = e.what(); }
    CHECK_EQ(address, g.at("saves.back"));
    CHECK(why.find("longjmp") != std::string::npos);
    g.recover();
    CHECK_EQ(g.run("jump_back", {5}), 0x0B10u);
}

void run_longjmp_loops(Bed& g) {
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("jump_once", {kRounds}), kRounds);
    CHECK(g.kernel.stack_stays());
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("jump_loop", {kRounds}), 5 * kRounds);                       // a setjmp in every round
    CHECK(g.kernel.stack_stays());
    CHECK_EQ(g.run("mixed", {2}), 6u);
    g.kernel.begin_rounds();
    CHECK_EQ(g.run("mixed", {20000}), 60000u);
    CHECK(g.kernel.stack_stays());
}

}  // namespace exceptions_test
