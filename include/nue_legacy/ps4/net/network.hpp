// The network of a PlayStation 4 title: libSceNet and the POSIX sockets of libkernel over the sockets of this machine, libSceNetCtl, libSceHttp, libSceSsl, and the online
// services (libSceNp*) as a console that is not signed in to them answers.
//
//   nue::legacy::ps4::add_network();                                            before load_module; the title sees a network where nobody answers
//   nue::legacy::ps4::add_network({.reach = nue::legacy::ps4::Reach::LocalNetwork});
#pragma once
#include <cstdint>
#include <string>

namespace nue::legacy::ps4 {

// How far the title's sockets go. What is farther answers as on a machine without that network: ENETUNREACH, and names are not found.
enum class Reach : uint8_t {
    Machine,                // only itself. Nothing listens outside this machine, so no firewall asks
    LocalNetwork,           // private, link-local, multicast and broadcast addresses too
    Internet                // everything, and the system's resolver for names
};
struct NetworkConfig {
    Reach reach = Reach::Machine;
    std::string online_id = "Player";                 // the name libSceNp gives the local user
    std::string trophies = "user:trophies/";          // where unlocked trophies are kept
};
void add_network(const NetworkConfig& config = {});

}  // namespace nue::legacy::ps4
