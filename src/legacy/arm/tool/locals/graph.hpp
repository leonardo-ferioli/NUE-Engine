// The statements of a function and which may follow which. What the emitters write and nothing more: labels, blocks, if, switch, for, try with one catch, goto. Any other
// statement ends the reading, with the reason.
#pragma once
#include "tool/locals/text.hpp"

namespace nue::legacy::arm::tool::locals {

struct Node {
    enum Kind : uint8_t {
        Statement,                      // up to its semicolon; text can go before it and behind it
        Head,                           // the condition of an if or a switch, the start of a for: text can go before the whole statement
        Fixed,                          // the condition and the step of a for: no text can go beside them
        Place,                          // a label, a case, the start of the function
        Landing,                        // behind the brace of a catch: the guest comes from nowhere in the text; text can go behind it
    } kind = Statement;
    bool bare = false;                  // the only statement of an if, an else or a for, without braces: what goes beside it needs them
    uint32_t first = 0, last = 0;       // its tokens, from first to before last
    uint32_t outer_first = 0, outer_last = 0;       // of a Head: the tokens of the whole statement
    uint32_t depth = 0;                 // how many loops it is in
    std::vector<uint32_t> next;
};

struct Graph {
    std::vector<Node> nodes;            // in the order of the text. 0: the start, whose first and last are the brace behind the function's name
    size_t labels = 0;
};

// `function`: the macro in front of the name, A32_FUNC or A64_FUNC.
bool read_graph(const Text& text, std::string_view function, Graph& graph, std::string* why);

}  // namespace nue::legacy::arm::tool::locals
