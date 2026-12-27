#include "dbg/dbg.hpp"
#include "rtl/format.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::dbg {
namespace {

std::string without_line_end(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

uint32_t DbgPrint(X86Context& ctx, uint32_t text, VarArgs arguments) {
    Kernel& k = Kernel::of(ctx);
    if (text) k.bridge.log(without_line_end(format(k, text, arguments)));
    return 0;
}

// Asks whoever sits at the debugger and gives how many characters he typed. With nobody there it is 0 at once: a title that asks again until it understands the answer needs
// SystemConfig::on_prompt.
uint32_t DbgPrompt(X86Context& ctx, uint32_t prompt, uint32_t response, uint32_t room) {
    Kernel& k = Kernel::of(ctx);
    const std::string question = k.text_at(prompt);
    k.bridge.log("DbgPrompt: " + without_line_end(question));
    const std::string answer = k.config.on_prompt ? k.config.on_prompt(question) : std::string();
    const uint32_t length = uint32_t(std::min<size_t>(answer.size(), room));
    if (!response || !room) return 0;
    std::memcpy(k.ptr<char>(response), answer.data(), length);
    if (length < room) *k.ptr<char>(response + length) = 0;
    return length;
}
}  // namespace

void add_print(Exports& e) {
    NUE_XBOX_EXPORT(e, DbgPrint);
    NUE_XBOX_EXPORT(e, DbgPrompt);
}

}  // namespace nue::legacy::xbox::system::dbg
