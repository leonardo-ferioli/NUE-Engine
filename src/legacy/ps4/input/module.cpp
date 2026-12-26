#include "module.hpp"

namespace nue::legacy::ps4 {
namespace input {
static InputConfig& state() { static auto* c = new InputConfig; return *c; }
const InputConfig& configuration() { return state(); }
}  // namespace input

void add_input(const InputConfig& config) {
    input::state() = config;
    input::add_pad();
    input::add_desktop();
}

}  // namespace nue::legacy::ps4
