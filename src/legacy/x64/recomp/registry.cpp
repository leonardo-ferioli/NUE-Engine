// Which function writes which instruction (emitter.h).
#include "emitter.h"

#include <unordered_map>

namespace nue::x64recomp {
namespace {
std::unordered_map<int, std::vector<EmitFunction>>& table() { static auto* t = new std::unordered_map<int, std::vector<EmitFunction>>; return *t; }
}  // namespace

Registry& registry() { static Registry r; return r; }
void Registry::add(ZydisMnemonic mnemonic, EmitFunction function) { table()[mnemonic].push_back(function); }
size_t Registry::size() const { return table().size(); }

bool Registry::emit(Emit& e) const {
    const auto it = table().find(e.in.info.mnemonic);
    if (it == table().end()) return false;
    for (const EmitFunction f : it->second)
        if (f(e)) return true;
    return false;
}

}  // namespace nue::x64recomp
