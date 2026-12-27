// Nothing yet: the package switch-ipc puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "nue_legacy/switch/bridge/service.hpp"

namespace nue::legacy::nx {
Result Service::call(Message&) { return kUnknownCommand; }
std::shared_ptr<Session> Session::create(Host&, std::shared_ptr<Service>) { return nullptr; }
}  // namespace nue::legacy::nx
