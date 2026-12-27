#include "dbg/dbg.hpp"

namespace nue::legacy::xbox::system {
namespace {
constexpr uint32_t kDebuggerEnabled = 88, kDebuggerNotPresent = 89, kBugCheckData = 162;
}  // namespace

void add_dbg(Kernel& k) {
    Exports& e = k.bridge.exports();
    dbg::add_print(e);
    dbg::add_breakpoints(e);
    dbg::add_symbols(e);
    *k.ptr<uint8_t>(k.add_variable(kDebuggerEnabled, 1)) = 0;
    *k.ptr<uint8_t>(k.add_variable(kDebuggerNotPresent, 1)) = 1;
    k.add_variable(kBugCheckData, 5 * 4);                           // the code and its four parameters: zeros as long as the console runs
}

}  // namespace nue::legacy::xbox::system
