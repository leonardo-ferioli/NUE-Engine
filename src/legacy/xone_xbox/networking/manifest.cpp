#include "networking/manifest.hpp"
#include "nue_legacy/xone/system.hpp"

#include "nue/core.h"
#include "nue/memory.h"
#include "nue/storage.h"

#include <cstdlib>

namespace nue::legacy::xone::xbox::networking {
namespace {
// Each element of a name, whatever its prefix. The manifest is a file that the title's tools wrote: comments and attributes are all that has to be told apart.
struct Element {
    std::string_view attributes;
    std::string get(std::string_view name) const {
        for (size_t at = attributes.find(name); at != attributes.npos; at = attributes.find(name, at + 1)) {
            if (at == 0 || std::string_view(" \t\r\n").find(attributes[at - 1]) == std::string_view::npos) continue;
            size_t p = attributes.find_first_not_of(" \t\r\n", at + name.size());
            if (p == attributes.npos || attributes[p] != '=') continue;
            p = attributes.find_first_not_of(" \t\r\n", p + 1);
            if (p == attributes.npos || (attributes[p] != '"' && attributes[p] != '\'')) return {};
            const size_t end = attributes.find(attributes[p], p + 1);
            return end == attributes.npos ? std::string() : std::string(attributes.substr(p + 1, end - p - 1));
        }
        return {};
    }
};
std::vector<Element> elements(std::string_view xml, std::string_view name) {
    std::vector<Element> found;
    for (size_t at = xml.find('<'); at != xml.npos; at = xml.find('<', at + 1)) {
        if (xml.substr(at, 4) == "<!--") { at = xml.find("-->", at); if (at == xml.npos) break; continue; }
        const size_t end = xml.find('>', at);
        if (end == xml.npos) break;
        const std::string_view tag = xml.substr(at + 1, end - at - 1);
        const size_t space = tag.find_first_of(" \t\r\n/");
        std::string_view called = tag.substr(0, space);
        if (const size_t colon = called.find(':'); colon != called.npos) called.remove_prefix(colon + 1);
        if (called == name) found.push_back({space == tag.npos ? std::string_view() : tag.substr(space)});
        at = end;
    }
    return found;
}
}  // namespace

std::vector<AssociationTemplate> association_templates(std::string_view manifest) {
    std::vector<Socket> sockets;
    for (const Element& e : elements(manifest, "SocketDescription")) {
        const std::string port = e.get("BoundPort");                            // a number, or "Dynamic/<number>"
        sockets.push_back({e.get("Name"), e.get("SecureIpProtocol"), uint16_t(std::strtoul(port.c_str(), nullptr, 10))});
    }
    const auto socket = [&](const std::string& name) { for (const Socket& s : sockets) if (s.name == name) return s; return Socket{name, {}, 0}; };
    std::vector<AssociationTemplate> all;
    for (const Element& e : elements(manifest, "SecureDeviceAssociationTemplate")) all.push_back({e.get("Name"), socket(e.get("InitiatorSocketDescription")), socket(e.get("AcceptorSocketDescription"))});
    return all;
}

std::optional<AssociationTemplate> template_of_title(std::string_view name) {
    static const std::vector<AssociationTemplate> all = [] {
        const SystemConfig& c = configuration();
        std::string root;
        for (const Drive& d : c.drives) if (d.letter == c.current_drive) root = d.root;
        void* data = nullptr;
        size_t size = 0;
        if (NUE_FAILED(nue_file_load((root + "AppxManifest.xml").c_str(), &data, &size))) return std::vector<AssociationTemplate>();
        auto found = association_templates({static_cast<const char*>(data), size});
        nue_free(data);
        return found;
    }();
    for (const AssociationTemplate& t : all) if (t.name == name) return t;
    NUE_LOGI("xone", "the title's manifest has no association template %.*s", int(name.size()), name.data());
    return std::nullopt;
}

}  // namespace nue::legacy::xone::xbox::networking
