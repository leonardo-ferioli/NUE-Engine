// Nothing yet: package dol-threads puts its own code in this file's place. Until then no name is known, and a program with threads cannot run.
#include "guest_impl.hpp"

namespace nue::legacy::dol::bridge {

bool GuestImpl::bind_symbols(std::span<const Name> names, std::string* missing) {
    if (missing) {
        missing->clear();
        for (const Name& n : names) *missing += (missing->empty() ? "" : ", ") + std::string(n.name ? n.name : "?");
    }
    return false;
}

}  // namespace nue::legacy::dol::bridge
