// What the title's manifest (AppxManifest.xml, next to the program) says of its secure sockets.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::xone::xbox::networking {

struct Socket { std::string name, protocol; uint16_t port = 0; };              // port 0: the system chooses it
struct AssociationTemplate { std::string name; Socket initiator, acceptor; };
std::vector<AssociationTemplate> association_templates(std::string_view manifest);
std::optional<AssociationTemplate> template_of_title(std::string_view name);

}  // namespace nue::legacy::xone::xbox::networking
