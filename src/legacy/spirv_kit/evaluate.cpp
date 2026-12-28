// The two halves put together: load() reads a module and checks it, run() sends one invocation through it, run_quad() four that lie next to each other.
#include "nue_legacy/spirv_kit/evaluate.hpp"

#include "check/check.hpp"
#include "load/program.hpp"
#include "run/machine.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::spirv {
namespace {

using detail::Fault;
using detail::Machine;

std::string message(const Fault& fault) { return "word " + std::to_string(fault.word) + ": " + fault.text; }

bool answer(std::string* error, std::string text) {           // true when there is nothing to say
    const bool good = text.empty();
    if (error) *error = std::move(text);
    return good;
}

// Runs a machine to where it needs its neighbours, or to its end. What it returns says why it could do neither.
std::string go_on(Machine& machine, Machine::State& state) {
    try {
        state = machine.run();
        if (state == Machine::State::Done) machine.finish();
        return {};
    } catch (const Fault& fault) {
        return message(fault);
    }
}

// The values of four pixels that came to the same instruction, and what each of them sees change: 0 and 1 are the first row, 2 and 3 the second.
void give_changes(std::vector<Machine>& pixels) {
    const bool fine = pixels[0].fine();
    const size_t count = pixels[0].wanted().size();
    std::array<Vec4, 4> values{};
    for (size_t i = 0; i < 4; ++i) std::copy_n(pixels[i].wanted().begin(), count, values[i].begin());
    for (size_t i = 0; i < 4; ++i) {
        const size_t left = fine ? i & 2 : 0, top = fine ? i & 1 : 0;       // the first pixel of its row and of its column
        Vec4 dx{}, dy{};
        for (size_t c = 0; c < count; ++c) {
            dx[c] = values[left + 1][c] - values[left][c];
            dy[c] = values[top + 2][c] - values[top][c];
        }
        pixels[i].resume(dx, dy, Machine::Changes::Known);
    }
}

}  // namespace

struct Evaluator::Impl {
    std::unique_ptr<detail::Program> program;                 // nullptr: nothing loaded, or something that was refused
};

Evaluator::Evaluator() : impl_(std::make_unique<Impl>()) {}
Evaluator::~Evaluator() = default;

bool Evaluator::load(std::span<const uint32_t> words, std::string* error) {
    impl_->program.reset();
    try {
        auto program = detail::read(words);
        detail::check(*program);
        impl_->program = std::move(program);
    } catch (const Fault& fault) {
        return answer(error, message(fault));
    }
    return answer(error, {});
}

bool Evaluator::run(Invocation& invocation, std::string* error) {
    if (!impl_->program) return answer(error, "no module is loaded");
    Machine machine(*impl_->program, invocation);
    for (Machine::State state = Machine::State::Derivative; state != Machine::State::Done;) {
        std::string trouble = go_on(machine, state);
        if (!trouble.empty()) return answer(error, std::move(trouble));
        if (state == Machine::State::Derivative) machine.resume({}, {}, Machine::Changes::Alone);
    }
    return answer(error, {});
}

// Each pixel runs until it asks for a change. When all four ask at the same place, they get it. When they do not, those that are behind go on without one: the others
// went another way and will not come to that place, or came to it already.
bool Evaluator::run_quad(std::array<Invocation, 4>& quad, std::string* error) {
    if (!impl_->program) return answer(error, "no module is loaded");
    std::vector<Machine> pixels;
    pixels.reserve(quad.size());
    for (Invocation& invocation : quad) pixels.emplace_back(*impl_->program, invocation);
    std::array<Machine::State, 4> states{};
    std::array<bool, 4> goes{true, true, true, true};
    for (;;) {
        for (size_t i = 0; i < pixels.size(); ++i) {
            if (!goes[i]) continue;
            std::string trouble = go_on(pixels[i], states[i]);
            if (!trouble.empty()) return answer(error, "pixel " + std::to_string(i) + ": " + trouble);
        }
        std::vector<uint32_t> first;
        for (size_t i = 0; i < pixels.size(); ++i) {
            if (states[i] == Machine::State::Done) continue;
            std::vector<uint32_t> at = pixels[i].position();
            if (first.empty() || at < first) first = std::move(at);
        }
        if (first.empty()) return answer(error, {});          // all four are done
        for (size_t i = 0; i < pixels.size(); ++i) goes[i] = states[i] != Machine::State::Done && pixels[i].position() == first;
        if (std::all_of(goes.begin(), goes.end(), [](bool g) { return g; })) give_changes(pixels);
        else for (size_t i = 0; i < pixels.size(); ++i) if (goes[i]) pixels[i].resume({}, {}, Machine::Changes::Apart);
    }
}

}  // namespace nue::legacy::spirv
