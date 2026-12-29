// The two halves of look_up(): who answers, and who waits for it.
#pragma once
#include "nue_legacy/host_sockets/resolver.hpp"

namespace nue::legacy::host_sockets::host {

using Ask = std::function<Resolved(const std::string&)>;
Resolved ask_system(const std::string& name);                       // getaddrinfo: it waits, for seconds if need be
// The question in a thread of its own. `ask` may still run after the Lookup is gone, so it holds on to nothing that ends before it.
std::unique_ptr<Lookup> look_up_with(Ask ask, std::string name, std::function<void(const Resolved&)> then);

}  // namespace nue::legacy::host_sockets::host
